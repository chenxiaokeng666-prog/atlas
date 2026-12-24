#pragma once

/// @file task_group.hpp
/// TaskGroup (fork/join with exception propagation) and cooperative
/// cancellation tokens.

#include <atomic>
#include <exception>
#include <memory>
#include <mutex>
#include <utility>

#include "atlas/runtime/thread_pool.hpp"

namespace atlas::runtime {

/// Read-only view of a cancellation flag. A default-constructed token is
/// never cancelled. Copies share the same flag.
class CancellationToken {
 public:
  CancellationToken() = default;
  [[nodiscard]] bool is_cancelled() const noexcept {
    return flag_ && flag_->load(std::memory_order_acquire);
  }

 private:
  friend class CancellationSource;
  friend class TaskGroup;
  explicit CancellationToken(std::shared_ptr<std::atomic<bool>> flag) : flag_(std::move(flag)) {}
  std::shared_ptr<std::atomic<bool>> flag_;
};

/// Owner of a cancellation flag. Cancellation is cooperative: running work
/// observes it only when it checks a token.
class CancellationSource {
 public:
  CancellationSource() : flag_(std::make_shared<std::atomic<bool>>(false)) {}
  void cancel() noexcept { flag_->store(true, std::memory_order_release); }
  [[nodiscard]] bool is_cancelled() const noexcept {
    return flag_->load(std::memory_order_acquire);
  }
  [[nodiscard]] CancellationToken token() const { return CancellationToken(flag_); }

 private:
  std::shared_ptr<std::atomic<bool>> flag_;
};

/// A set of tasks that can be waited on together.
///
///  * run() may be called concurrently, including from tasks in the group.
///  * wait() blocks until every task started by run() has finished, helping
///    to execute queued pool tasks meanwhile (so waiting from inside a pool
///    task does not deadlock). It then rethrows the first exception thrown
///    by any task in the group.
///  * When a task throws, the group is cancelled: tasks that have not yet
///    started are skipped.
///  * The destructor waits for outstanding tasks but swallows exceptions;
///    call wait() to observe them.
///  * The pool must outlive the group.
class TaskGroup {
 public:
  explicit TaskGroup(ThreadPool& pool);
  ~TaskGroup();

  TaskGroup(const TaskGroup&) = delete;
  TaskGroup& operator=(const TaskGroup&) = delete;

  template <class F>
  void run(F&& f) {
    state_->outstanding.fetch_add(1, std::memory_order_relaxed);
    try {
      pool_->post(Task([state = state_, fn = std::forward<F>(f)]() mutable {
        execute(*state, fn);
        finish(*state);
      }));
    } catch (...) {
      // The task was never queued (pool shut down, or out of memory): undo
      // the count, or wait() and the destructor would never return.
      finish(*state_);
      throw;
    }
  }

  void wait();
  void cancel() noexcept { state_->cancelled->store(true, std::memory_order_release); }
  [[nodiscard]] bool is_cancelled() const noexcept {
    return state_->cancelled->load(std::memory_order_acquire);
  }
  /// Token that observes this group's cancellation.
  [[nodiscard]] CancellationToken token() const { return CancellationToken(state_->cancelled); }

  [[nodiscard]] ThreadPool& pool() const noexcept { return *pool_; }

 private:
  struct State {
    std::atomic<std::size_t> outstanding{0};
    std::atomic<std::size_t> waiters{0};  ///< threads blocked in wait_impl()
    std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex;  ///< guards `error`
    std::exception_ptr error;
    ThreadPool* pool = nullptr;
  };

  template <class F>
  static void execute(State& state, F& fn) {
    if (state.cancelled->load(std::memory_order_acquire)) {
      return;
    }
    try {
      fn();
    } catch (...) {
      {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.error) {
          state.error = std::current_exception();
        }
      }
      state.cancelled->store(true, std::memory_order_release);
    }
  }
  static void finish(State& state);
  void wait_impl(bool rethrow);

  ThreadPool* pool_;
  std::shared_ptr<State> state_;
};

}  // namespace atlas::runtime
