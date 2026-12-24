#include "atlas/runtime/task_group.hpp"

#include <thread>

namespace atlas::runtime {

TaskGroup::TaskGroup(ThreadPool& pool) : pool_(&pool), state_(std::make_shared<State>()) {
  state_->pool = &pool;
}

TaskGroup::~TaskGroup() {
  wait_impl(false);
}

void TaskGroup::finish(State& state) {
  // seq_cst pairs with the waiter's registration in wait_impl(): either the
  // waiter observes outstanding == 0 before blocking, or we observe its
  // registration and wake it.
  if (state.outstanding.fetch_sub(1, std::memory_order_seq_cst) == 1) {
    if (state.waiters.load(std::memory_order_seq_cst) > 0) {
      state.pool->notify_waiters();
    }
  }
}

void TaskGroup::wait() {
  wait_impl(true);
}

void TaskGroup::wait_impl(bool rethrow) {
  State& state = *state_;
  bool slept = false;
  while (state.outstanding.load(std::memory_order_acquire) != 0) {
    // Help: run any queued task of the pool. This keeps nested waits
    // (a pool task waiting on a group) deadlock-free.
    if (pool_->try_run_one()) {
      continue;
    }
    // Brief bounded spin: fine-grained fork-join operations usually finish
    // within microseconds, far below the cost of a sleep/wake round trip.
    bool progressed = false;
    for (int k = 0; k < 2048; ++k) {
      if (state.outstanding.load(std::memory_order_acquire) == 0) {
        progressed = true;
        break;
      }
      if ((k & 63) == 63) {
        std::this_thread::yield();
        if (pool_->try_run_one()) {
          progressed = true;
          break;
        }
      }
    }
    if (progressed) {
      continue;
    }
    // Block until the group finishes OR new work is queued anywhere in the
    // pool. Waiting on the pool's wake-up channel (rather than only on group
    // completion) matters: tasks of this group that are running elsewhere
    // may still spawn subtasks we should help with. An earlier version slept
    // on group completion only, which let a waiting worker sit idle while
    // stealable work appeared (see PERFORMANCE_AUDIT finding P-5).
    state.waiters.fetch_add(1, std::memory_order_seq_cst);
    pool_->wait_for_work_or_done(state.outstanding);
    state.waiters.fetch_sub(1, std::memory_order_seq_cst);
    slept = true;
  }
  if (slept) {
    pool_->pass_on_wakeup();
  }
  std::exception_ptr error;
  {
    std::lock_guard<std::mutex> lock(state.mutex);
    error = std::exchange(state.error, nullptr);
  }
  if (rethrow && error) {
    std::rethrow_exception(error);
  }
}

}  // namespace atlas::runtime
