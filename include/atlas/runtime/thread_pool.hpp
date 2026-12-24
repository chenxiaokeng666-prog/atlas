#pragma once

/// @file thread_pool.hpp
/// The Atlas CPU thread pool.
///
/// Concurrency guarantees
/// ----------------------
///  * All public member functions are thread-safe unless stated otherwise.
///  * Every task accepted by post()/submit() runs exactly once, including
///    tasks still queued when shutdown() is called (shutdown drains).
///  * Tasks submitted from inside a running task are accepted even while the
///    pool is shutting down, so in-flight work can finish.
///  * Submissions from other threads after shutdown() has begun throw
///    AtlasError(ErrorCode::shutdown).
///  * An exception escaping a post()-ed task is caught, counted in
///    RuntimeStats::uncaught_exceptions and logged; use submit() (future) or
///    TaskGroup to propagate exceptions to the caller.
///  * No ordering is guaranteed between independent tasks.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

#include "atlas/runtime/task.hpp"

namespace atlas::runtime {

/// Queueing strategy used by a ThreadPool.
enum class SchedulerKind {
  /// One shared FIFO queue; every worker pulls from it.
  central_queue,
  /// Per-worker deques: owners pop newest-first (LIFO), idle workers steal
  /// oldest-first (FIFO) from a random victim. Submissions from inside a
  /// task go to the submitting worker's deque; external submissions are
  /// dealt round-robin across worker deques.
  work_stealing,
};

[[nodiscard]] std::string_view to_string(SchedulerKind kind) noexcept;

struct ThreadPoolOptions {
  /// Number of worker threads; 0 selects std::thread::hardware_concurrency()
  /// (at least 1). Values above 4096 throw AtlasError(invalid_argument).
  std::size_t num_threads = 0;
  SchedulerKind scheduler = SchedulerKind::work_stealing;
  /// Record per-worker busy time (two clock reads per task). Off by default
  /// so that measurement does not silently perturb normal execution.
  bool enable_timing = false;
  /// Polling iterations an idle worker performs before blocking on a
  /// condition variable. Spinning lowers wake-up latency for back-to-back
  /// fine-grained parallel operations (e.g. iterative solvers) at the cost
  /// of briefly burning CPU when the pool goes idle. 0 disables spinning.
  /// See docs/performance/audit.md for measurements.
  std::size_t spin_iterations = 4096;
};

struct WorkerStats {
  std::uint64_t tasks_executed = 0;
  std::uint64_t tasks_stolen = 0;         ///< tasks this worker obtained by stealing
  std::uint64_t steal_attempts = 0;       ///< victim queues probed
  std::uint64_t failed_steals = 0;        ///< probes that found nothing
  std::uint64_t sleeps = 0;               ///< times the worker blocked for lack of work
  std::uint64_t peak_queue_depth = 0;     ///< maximum length of this worker's deque
  std::chrono::nanoseconds busy_time{0};  ///< only populated when timing is enabled
};

struct RuntimeStats {
  std::size_t num_workers = 0;
  SchedulerKind scheduler = SchedulerKind::work_stealing;
  bool timing_enabled = false;
  std::uint64_t tasks_submitted = 0;
  std::uint64_t tasks_executed = 0;             ///< by workers and helping threads
  std::uint64_t tasks_executed_by_helpers = 0;  ///< by non-worker threads in try_run_one()
  std::uint64_t uncaught_exceptions = 0;
  std::uint64_t global_queue_peak_depth = 0;
  std::chrono::nanoseconds uptime{0};  ///< since construction or reset_stats()
  std::vector<WorkerStats> workers;

  /// Fraction of worker time spent executing tasks, in [0, 1]. Returns
  /// std::nullopt when timing was disabled.
  [[nodiscard]] std::optional<double> utilization() const;
};

class ThreadPool {
 public:
  explicit ThreadPool(ThreadPoolOptions options = {});
  /// Drains all queued tasks and joins the workers.
  ~ThreadPool();

  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;
  ThreadPool(ThreadPool&&) = delete;
  ThreadPool& operator=(ThreadPool&&) = delete;

  [[nodiscard]] std::size_t num_workers() const noexcept;
  [[nodiscard]] SchedulerKind scheduler() const noexcept;

  /// Enqueues a fire-and-forget task.
  void post(Task task);

  /// Enqueues `f(args...)` and returns a future for its result. Exceptions
  /// thrown by f are delivered through the future.
  template <class F, class... Args>
  auto submit(F&& f, Args&&... args)
      -> std::future<std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>> {
    using R = std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>;
    std::packaged_task<R()> task(
        [fn = std::forward<F>(f), tup = std::make_tuple(std::forward<Args>(args)...)]() mutable {
          return std::apply(std::move(fn), std::move(tup));
        });
    std::future<R> result = task.get_future();
    post(Task(std::move(task)));
    return result;
  }

  /// Runs one queued task on the calling thread, if any is available.
  /// Used by blocking operations (TaskGroup::wait) to help instead of idling.
  bool try_run_one();

  /// Blocks until every submitted task has finished. Must not be called from
  /// a task running on this pool (throws AtlasError(invalid_argument)).
  void wait_idle();

  /// Stops accepting external submissions, drains queued tasks and joins
  /// workers. Idempotent. Must not be called from one of this pool's tasks.
  void shutdown();
  [[nodiscard]] bool is_shutdown() const noexcept;

  /// Snapshot of the counters. Counters are relaxed atomics: while tasks
  /// run the snapshot is approximate; after wait_idle() returns it is exact.
  [[nodiscard]] RuntimeStats stats() const;
  /// Resets counters and the uptime clock. Not synchronized with running
  /// tasks: counts from tasks in flight may land on either side of the reset.
  void reset_stats();

  /// Index of the calling thread within this pool, or std::nullopt if the
  /// caller is not one of this pool's workers.
  [[nodiscard]] std::optional<std::size_t> current_worker_index() const noexcept;

  /// The pool whose worker is the calling thread, or nullptr.
  [[nodiscard]] static ThreadPool* current() noexcept;

 private:
  friend class TaskGroup;
  /// Blocks the caller until work is queued, `outstanding` reaches zero, or
  /// shutdown begins. The caller is counted as a sleeper, so new submissions
  /// wake it and it can help execute them.
  void wait_for_work_or_done(const std::atomic<std::size_t>& outstanding);
  /// Wakes all threads blocked in the pool's sleep channel.
  void notify_waiters();
  /// Wakes one sleeper if work is queued. A waiter that slept calls this when
  /// it leaves without looking for work, because it may have consumed the
  /// wake-up meant for that work.
  void pass_on_wakeup();

  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace atlas::runtime
