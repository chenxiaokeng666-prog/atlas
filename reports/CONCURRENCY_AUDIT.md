# Concurrency audit: thread pool and task groups (2026-12-23)

**Scope:** `src/runtime/thread_pool.cpp`, `src/runtime/task_group.cpp` and `include/atlas/runtime/task_group.hpp`, starting from commit `3434d3e`. The method was reading the code and writing down the argument for each property, then testing the failure paths found. This is the project's own review. It is not a formal proof, and no model checker has been run.

## Defects found and fixed

Both are counting errors on failure paths. Neither is in the lock-free algorithm.

1. **`ThreadPool::post` did not undo its counters when queueing ran out of memory.** The task was counted as pending before it was queued. If growing a queue threw `std::bad_alloc`, `wait_idle()` and `shutdown()` waited forever, and a task pushed to a worker's own deque leaked. Both paths were reproduced with an allocator that fails on demand (`tests/concurrency/test_post_allocation_failure.cpp`): the tests hung before the fix and pass after it.
2. **`TaskGroup::run` had the same flaw one level up.** If the pool rejected the task, for example after `shutdown()`, the group's destructor waited forever. No memory shortage is needed to reach this. The test is `TaskGroup.RunOnShutDownPoolThrowsAndDoesNotHang`.

After the fix, 372 of 372 tests passed on Windows with GCC (examples and benchmarks not built), and the thread pool, parallel, task graph and allocation-failure suites each passed 30 repeats. The sanitizer jobs run in CI and had not yet run on this change when this was written.

## Properties checked by reasoning

| Property | Argument |
|---|---|
| A thief sees the complete task | The owner publishes with a release store of `bottom_`; the thief reads `bottom_` with a sequentially consistent load. |
| The owner and a thief never take the same task | On the last element, the owner stores `bottom_` then loads `top_`, and a thief loads `top_` then `bottom_`, all sequentially consistent. At least one of them sees the other, and a compare-and-swap on `top_` decides. |
| Two thieves never take the same task | Each must advance `top_` from the value it read. Only one compare-and-swap succeeds. |
| No ABA problem | Indices are 64-bit and `top_` only increases. |
| Growing the deque is safe while thieves read | The old array is not modified after the copy, and it is kept until the deque is destroyed. |
| No lost wake-up | A poster increments `queued_` and then reads `sleeping_`. A worker increments `sleeping_` and then checks `queued_`. All are sequentially consistent, so one of them sees the other. A `TaskGroup` waiter can also consume a wake-up and then leave because its group finished; it passes the wake-up on. That case was found by reading the code and has no test that reproduces it. |
| Shutdown does not miss a task | It waits for posters already inside `post()`, joins the workers, then waits for the pending count to reach zero. |

## Expected behaviour that can look like a bug

- A steal can fail because another thread won the race, although the deque was not empty. Workers retry while `queued_` is above zero.
- A woken worker can find nothing to do, because `queued_` is raised just before the task becomes visible.
- Cancellation is cooperative. A task that is already running finishes unless it checks its token.

## Remaining risks

- **No exhaustive checking.** ThreadSanitizer and the stress tests cover only the interleavings that happened. A clean run is not proof. Checking the deque with a tool such as GenMC is the most useful next step.
- **Limited ARM coverage.** ARM has a weaker memory model than x86. The deque has not had a dedicated long stress run on ARM Linux.
- **Memory is held.** Arrays replaced by growth are freed only when the pool is destroyed. Their total size is less than that of the current array.
- **Allocation failure elsewhere.** The new tests cover queue growth only, not every allocation in the library.
