#include "atlas/runtime/thread_pool.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif

#include "atlas/core/error.hpp"
#include "atlas/core/logging.hpp"
#include "atlas/core/types.hpp"

namespace atlas::runtime {

std::string_view to_string(SchedulerKind kind) noexcept {
  switch (kind) {
    case SchedulerKind::central_queue:
      return "central_queue";
    case SchedulerKind::work_stealing:
      return "work_stealing";
  }
  return "unknown";
}

std::optional<double> RuntimeStats::utilization() const {
  if (!timing_enabled || num_workers == 0 || uptime.count() <= 0) {
    return std::nullopt;
  }
  double busy = 0.0;
  for (const auto& w : workers) {
    busy += static_cast<double>(w.busy_time.count());
  }
  const double capacity = static_cast<double>(uptime.count()) * static_cast<double>(num_workers);
  return std::clamp(busy / capacity, 0.0, 1.0);
}

namespace {

/// Mutex-protected FIFO, used for the central queue and for per-worker
/// inboxes of tasks posted from outside the pool (ADR-0005).
class WorkQueue {
 public:
  void push_back(Task&& task) {
    std::lock_guard<std::mutex> lock(mutex_);
    tasks_.push_back(std::move(task));
    peak_ = std::max<std::uint64_t>(peak_, tasks_.size());
  }
  bool pop_back(Task& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (tasks_.empty()) {
      return false;
    }
    out = std::move(tasks_.back());
    tasks_.pop_back();
    return true;
  }
  bool pop_front(Task& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (tasks_.empty()) {
      return false;
    }
    out = std::move(tasks_.front());
    tasks_.pop_front();
    return true;
  }
  std::uint64_t peak() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return peak_;
  }
  void reset_peak() {
    std::lock_guard<std::mutex> lock(mutex_);
    peak_ = tasks_.size();
  }

 private:
  mutable std::mutex mutex_;
  std::deque<Task> tasks_;
  std::uint64_t peak_ = 0;
};

/// Chase-Lev work-stealing deque (Chase & Lev, SPAA 2005), with the C11
/// memory orderings of Le, Pop, Cohen & Zappa Nardelli (PPoPP 2013), made
/// slightly stronger (seq_cst on top/bottom instead of standalone fences) so
/// ThreadSanitizer can model it. Only the owning worker may push() and pop();
/// any thread may steal(). Elements are raw Task callables (one word each,
/// see detail::TaskAccess). Retired arrays are kept until destruction, so a
/// thief that read an old array pointer never touches freed memory.
/// See docs/architecture/decisions/0005-chase-lev-deques.md.
class ChaseLevDeque {
 public:
  ChaseLevDeque() {
    arrays_.push_back(std::make_unique<Array>(kInitialCapacity));
    array_.store(arrays_.back().get(), std::memory_order_relaxed);
  }
  ChaseLevDeque(const ChaseLevDeque&) = delete;
  ChaseLevDeque& operator=(const ChaseLevDeque&) = delete;
  ~ChaseLevDeque() {
    while (void* p = pop()) {
      (void)detail::TaskAccess::adopt(p);  // destroys the callable
    }
  }

  /// Owner only. Strong guarantee: growing may throw std::bad_alloc, in which
  /// case the deque is unchanged and `task` still owns its callable.
  void push(Task& task) {
    const std::int64_t b = bottom_.load(std::memory_order_relaxed);
    const std::int64_t t = top_.load(std::memory_order_acquire);
    Array* a = array_.load(std::memory_order_relaxed);
    if (b - t > a->capacity - 1) {
      a = grow(a, b, t);
    }
    a->put(b, detail::TaskAccess::release(task));
    bottom_.store(b + 1, std::memory_order_release);
    const auto depth = static_cast<std::uint64_t>(b + 1 - t);
    if (depth > peak_.load(std::memory_order_relaxed)) {
      peak_.store(depth, std::memory_order_relaxed);
    }
  }

  /// Owner only. Newest first; nullptr when empty.
  void* pop() {
    const std::int64_t b = bottom_.load(std::memory_order_relaxed) - 1;
    Array* a = array_.load(std::memory_order_relaxed);
    bottom_.store(b, std::memory_order_seq_cst);
    std::int64_t t = top_.load(std::memory_order_seq_cst);
    if (t > b) {
      bottom_.store(b + 1, std::memory_order_relaxed);
      return nullptr;
    }
    void* item = a->get(b);
    if (t == b) {
      // Last element: race the thieves for it.
      if (!top_.compare_exchange_strong(t, t + 1, std::memory_order_seq_cst,
                                        std::memory_order_relaxed)) {
        item = nullptr;
      }
      bottom_.store(b + 1, std::memory_order_relaxed);
    }
    return item;
  }

  /// Any thread. Oldest first; nullptr when empty or when another thief won.
  void* steal() {
    std::int64_t t = top_.load(std::memory_order_seq_cst);
    const std::int64_t b = bottom_.load(std::memory_order_seq_cst);
    if (t >= b) {
      return nullptr;
    }
    Array* a = array_.load(std::memory_order_acquire);
    void* item = a->get(t);
    if (!top_.compare_exchange_strong(t, t + 1, std::memory_order_seq_cst,
                                      std::memory_order_relaxed)) {
      return nullptr;
    }
    return item;
  }

  std::uint64_t peak() const { return peak_.load(std::memory_order_relaxed); }
  void reset_peak() {
    const std::int64_t n =
        bottom_.load(std::memory_order_relaxed) - top_.load(std::memory_order_relaxed);
    peak_.store(n > 0 ? static_cast<std::uint64_t>(n) : 0, std::memory_order_relaxed);
  }

 private:
  static constexpr std::int64_t kInitialCapacity = 256;

  struct Array {
    explicit Array(std::int64_t cap)
        : capacity(cap),
          slots(std::make_unique<std::atomic<void*>[]>(static_cast<std::size_t>(cap))) {}
    void* get(std::int64_t i) const noexcept {
      return slots[static_cast<std::size_t>(i & (capacity - 1))].load(std::memory_order_relaxed);
    }
    void put(std::int64_t i, void* p) noexcept {
      slots[static_cast<std::size_t>(i & (capacity - 1))].store(p, std::memory_order_relaxed);
    }
    std::int64_t capacity;
    std::unique_ptr<std::atomic<void*>[]> slots;
  };

  Array* grow(Array* old, std::int64_t b, std::int64_t t) {
    auto bigger = std::make_unique<Array>(old->capacity * 2);
    for (std::int64_t i = t; i < b; ++i) {
      bigger->put(i, old->get(i));
    }
    Array* raw = bigger.get();
    arrays_.push_back(std::move(bigger));  // old array stays alive for thieves
    array_.store(raw, std::memory_order_release);
    return raw;
  }

  alignas(cache_line_size) std::atomic<std::int64_t> top_{0};
  alignas(cache_line_size) std::atomic<std::int64_t> bottom_{0};
  std::atomic<Array*> array_{nullptr};
  std::atomic<std::uint64_t> peak_{0};
  std::vector<std::unique_ptr<Array>> arrays_;  // owner only (and destructor)
};

/// Per-worker counters, padded to a cache line to avoid false sharing.
struct alignas(cache_line_size) WorkerCounters {
  std::atomic<std::uint64_t> executed{0};
  std::atomic<std::uint64_t> stolen{0};
  std::atomic<std::uint64_t> steal_attempts{0};
  std::atomic<std::uint64_t> failed_steals{0};
  std::atomic<std::uint64_t> sleeps{0};
  std::atomic<std::int64_t> busy_ns{0};

  void reset() {
    executed = 0;
    stolen = 0;
    steal_attempts = 0;
    failed_steals = 0;
    sleeps = 0;
    busy_ns = 0;
  }
};

struct alignas(cache_line_size) Worker {
  ChaseLevDeque deque;  // tasks spawned by this worker (lock-free)
  WorkQueue inbox;      // tasks posted from outside the pool (locked)
  WorkerCounters counters;
  std::uint64_t rng_state = 0;  // only touched by the owning thread
};

// Identifies the pool/worker the current thread belongs to, and the pool
// whose task the thread is currently executing (workers and helpers).
inline void cpu_relax() noexcept {
#if defined(__x86_64__) || defined(_M_X64)
  _mm_pause();
#else
  std::this_thread::yield();
#endif
}

thread_local ThreadPool* tls_worker_pool = nullptr;
thread_local std::size_t tls_worker_index = 0;
thread_local const void* tls_executing_pool = nullptr;

inline std::uint64_t relaxed_add(std::atomic<std::uint64_t>& a, std::uint64_t v = 1) {
  return a.fetch_add(v, std::memory_order_relaxed);
}

}  // namespace

class ThreadPool::Impl {
 public:
  Impl(ThreadPool* owner, ThreadPoolOptions options)
      : owner_(owner),
        options_(options),
        workers_(options.num_threads),
        start_time_(std::chrono::steady_clock::now()) {
    for (std::size_t i = 0; i < workers_.size(); ++i) {
      workers_[i].rng_state = 0x9E3779B97F4A7C15ULL * (i + 1);
    }
    threads_.reserve(workers_.size());
    try {
      for (std::size_t i = 0; i < workers_.size(); ++i) {
        threads_.emplace_back([this, i] { worker_loop(i); });
      }
    } catch (...) {
      shutdown();
      throw;
    }
  }

  ~Impl() { shutdown(); }

  std::size_t size() const noexcept { return workers_.size(); }
  SchedulerKind scheduler() const noexcept { return options_.scheduler; }

  void post(Task&& task) {
    require(task.valid(), ErrorCode::invalid_argument, "ThreadPool::post: empty task");
    const bool internal = tls_executing_pool == this || (tls_worker_pool == owner_);
    if (!internal) {
      external_posters_.fetch_add(1, std::memory_order_seq_cst);
      if (stopping_.load(std::memory_order_seq_cst)) {
        external_posters_.fetch_sub(1, std::memory_order_seq_cst);
        throw_error(ErrorCode::shutdown, "ThreadPool: submission after shutdown");
      }
    }
    pending_.fetch_add(1, std::memory_order_relaxed);
    submitted_.fetch_add(1, std::memory_order_relaxed);
    queued_.fetch_add(1, std::memory_order_seq_cst);
    try {
      if (options_.scheduler == SchedulerKind::work_stealing) {
        // Internal submissions go to the submitting worker's own deque.
        // External submissions are dealt round-robin across worker deques so
        // that a burst of tasks does not serialize every worker on a single
        // queue lock (measured: docs/performance/audit.md, finding P-2).
        // Only the owner may push to a Chase-Lev deque, so external
        // submissions go to the target worker's locked inbox instead.
        if (tls_worker_pool == owner_) {
          workers_[tls_worker_index].deque.push(task);
        } else {
          const auto target = static_cast<std::size_t>(
              next_victim_.fetch_add(1, std::memory_order_relaxed) % workers_.size());
          workers_[target].inbox.push_back(std::move(task));
        }
      } else {
        global_.push_back(std::move(task));
      }
    } catch (...) {
      // Queueing ran out of memory. Undo the accounting, or wait_idle() and
      // shutdown() would wait forever for a task that was never queued.
      queued_.fetch_sub(1, std::memory_order_seq_cst);
      submitted_.fetch_sub(1, std::memory_order_relaxed);
      finish_pending();
      if (!internal) {
        external_posters_.fetch_sub(1, std::memory_order_seq_cst);
      }
      throw;
    }
    if (!internal) {
      external_posters_.fetch_sub(1, std::memory_order_seq_cst);
    }
    if (sleeping_.load(std::memory_order_seq_cst) > 0) {
      std::lock_guard<std::mutex> lock(sleep_mutex_);
      sleep_cv_.notify_one();
    }
  }

  bool try_run_one() {
    Task task;
    bool stolen = false;
    const bool is_worker = tls_worker_pool == owner_;
    if (is_worker) {
      if (!find_task(tls_worker_index, task, stolen)) {
        return false;
      }
      run_task(task, &workers_[tls_worker_index].counters);
    } else {
      if (!find_task_external(task)) {
        return false;
      }
      run_task(task, nullptr);
    }
    return true;
  }

  void wait_idle() {
    require(tls_worker_pool != owner_ && tls_executing_pool != this, ErrorCode::invalid_argument,
            "ThreadPool::wait_idle called from a task of the same pool (would deadlock)");
    std::unique_lock<std::mutex> lock(idle_mutex_);
    idle_cv_.wait(lock, [this] { return pending_.load(std::memory_order_acquire) == 0; });
  }

  void shutdown() {
    {
      std::lock_guard<std::mutex> guard(shutdown_mutex_);
      if (joined_) {
        return;
      }
      require(tls_worker_pool != owner_ && tls_executing_pool != this, ErrorCode::invalid_argument,
              "ThreadPool::shutdown called from a task of the same pool (would deadlock)");
      stopping_.store(true, std::memory_order_seq_cst);
      // Wait for external post() calls that passed the stopping_ check.
      while (external_posters_.load(std::memory_order_seq_cst) != 0) {
        std::this_thread::yield();
      }
      {
        std::lock_guard<std::mutex> lock(sleep_mutex_);
        sleep_cv_.notify_all();
      }
      for (auto& t : threads_) {
        if (t.joinable()) {
          t.join();
        }
      }
      // Tasks posted by helper threads after the workers exited are run here.
      while (pending_.load(std::memory_order_acquire) != 0) {
        if (!try_run_one()) {
          std::this_thread::yield();
        }
      }
      joined_ = true;
    }
  }

  bool is_shutdown() const noexcept { return stopping_.load(std::memory_order_acquire); }

  RuntimeStats stats() const {
    RuntimeStats s;
    s.num_workers = workers_.size();
    s.scheduler = options_.scheduler;
    s.timing_enabled = options_.enable_timing;
    s.tasks_submitted = submitted_.load(std::memory_order_relaxed);
    s.tasks_executed_by_helpers = helper_executed_.load(std::memory_order_relaxed);
    s.uncaught_exceptions = uncaught_.load(std::memory_order_relaxed);
    s.global_queue_peak_depth = global_.peak();
    {
      std::lock_guard<std::mutex> lock(stats_mutex_);
      s.uptime = std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now() - start_time_);
    }
    s.tasks_executed = s.tasks_executed_by_helpers;
    s.workers.reserve(workers_.size());
    for (const auto& w : workers_) {
      WorkerStats ws;
      ws.tasks_executed = w.counters.executed.load(std::memory_order_relaxed);
      ws.tasks_stolen = w.counters.stolen.load(std::memory_order_relaxed);
      ws.steal_attempts = w.counters.steal_attempts.load(std::memory_order_relaxed);
      ws.failed_steals = w.counters.failed_steals.load(std::memory_order_relaxed);
      ws.sleeps = w.counters.sleeps.load(std::memory_order_relaxed);
      ws.peak_queue_depth = std::max(w.deque.peak(), w.inbox.peak());
      ws.busy_time = std::chrono::nanoseconds(w.counters.busy_ns.load(std::memory_order_relaxed));
      s.tasks_executed += ws.tasks_executed;
      s.workers.push_back(ws);
    }
    return s;
  }

  void reset_stats() {
    for (auto& w : workers_) {
      w.counters.reset();
      w.deque.reset_peak();
      w.inbox.reset_peak();
    }
    global_.reset_peak();
    submitted_ = 0;
    helper_executed_ = 0;
    uncaught_ = 0;
    std::lock_guard<std::mutex> lock(stats_mutex_);
    start_time_ = std::chrono::steady_clock::now();
  }

  void wait_for_work_or_done(const std::atomic<std::size_t>& outstanding) {
    std::unique_lock<std::mutex> lock(sleep_mutex_);
    sleeping_.fetch_add(1, std::memory_order_seq_cst);
    sleep_cv_.wait(lock, [&] {
      return queued_.load(std::memory_order_seq_cst) > 0 ||
             outstanding.load(std::memory_order_seq_cst) == 0 ||
             stopping_.load(std::memory_order_seq_cst);
    });
    sleeping_.fetch_sub(1, std::memory_order_seq_cst);
  }

  void notify_waiters() {
    std::lock_guard<std::mutex> lock(sleep_mutex_);
    sleep_cv_.notify_all();
  }

  void pass_on_wakeup() {
    if (queued_.load(std::memory_order_seq_cst) > 0) {
      std::lock_guard<std::mutex> lock(sleep_mutex_);
      sleep_cv_.notify_one();
    }
  }

  std::optional<std::size_t> current_worker_index() const noexcept {
    if (tls_worker_pool == owner_) {
      return tls_worker_index;
    }
    return std::nullopt;
  }

 private:
  std::uint64_t next_random(std::size_t self) {
    std::uint64_t& x = workers_[self].rng_state;  // xorshift64
    x ^= x << 13U;
    x ^= x >> 7U;
    x ^= x << 17U;
    return x;
  }

  /// Accounts for a successful pop; returns `got` unchanged.
  bool consumed(bool got) {
    if (got) {
      queued_.fetch_sub(1, std::memory_order_seq_cst);
    }
    return got;
  }

  bool take_from_victim(std::size_t victim, Task& task) {
    if (void* p = workers_[victim].deque.steal()) {
      task = detail::TaskAccess::adopt(p);
      return true;
    }
    return workers_[victim].inbox.pop_front(task);
  }

  bool steal(std::size_t self, Task& task, bool& stolen) {
    const std::size_t n = workers_.size();
    if (n <= 1) {
      return false;
    }
    auto& counters = workers_[self].counters;
    const std::size_t start = static_cast<std::size_t>(next_random(self) % n);
    for (std::size_t k = 0; k < n; ++k) {
      const std::size_t victim = (start + k) % n;
      if (victim == self) {
        continue;
      }
      relaxed_add(counters.steal_attempts);
      if (take_from_victim(victim, task)) {
        // Counted at acquisition (before the task runs) so the count is
        // visible to anyone synchronizing with the task's completion.
        relaxed_add(counters.stolen);
        stolen = true;
        return true;
      }
      relaxed_add(counters.failed_steals);
    }
    return false;
  }

  bool find_task(std::size_t self, Task& task, bool& stolen) {
    stolen = false;
    if (options_.scheduler == SchedulerKind::central_queue) {
      return consumed(global_.pop_front(task));
    }
    if (void* p = workers_[self].deque.pop()) {
      task = detail::TaskAccess::adopt(p);
      return consumed(true);
    }
    if (workers_[self].inbox.pop_front(task)) {
      return consumed(true);
    }
    if (global_.pop_front(task)) {
      return consumed(true);
    }
    return consumed(steal(self, task, stolen));
  }

  bool find_task_external(Task& task) {
    if (global_.pop_front(task)) {
      return consumed(true);
    }
    if (options_.scheduler == SchedulerKind::work_stealing) {
      for (std::size_t i = 0; i < workers_.size(); ++i) {
        if (take_from_victim(i, task)) {
          return consumed(true);
        }
      }
    }
    return false;
  }

  void run_task(Task& task, WorkerCounters* counters) {
    const void* previous = tls_executing_pool;
    tls_executing_pool = this;
    const bool timing = options_.enable_timing && counters != nullptr;
    const auto t0 =
        timing ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    try {
      task();
    } catch (const std::exception& e) {
      uncaught_.fetch_add(1, std::memory_order_relaxed);
      log_error("ThreadPool: uncaught exception in posted task: ", e.what());
    } catch (...) {
      uncaught_.fetch_add(1, std::memory_order_relaxed);
      log_error("ThreadPool: uncaught non-standard exception in posted task");
    }
    task = Task();  // destroy captured state before signalling completion
    if (timing) {
      const auto dt = std::chrono::steady_clock::now() - t0;
      counters->busy_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(dt).count(),
                                  std::memory_order_relaxed);
    }
    if (counters != nullptr) {
      relaxed_add(counters->executed);
    } else {
      helper_executed_.fetch_add(1, std::memory_order_relaxed);
    }
    tls_executing_pool = previous;
    finish_pending();
  }

  /// Removes one task from pending_ and wakes wait_idle() at zero.
  void finish_pending() {
    if (pending_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
      std::lock_guard<std::mutex> lock(idle_mutex_);
      idle_cv_.notify_all();
    }
  }

  /// Bounded polling before sleeping. Returns true if work appeared.
  bool spin_for_work() const noexcept {
    for (std::size_t k = 0; k < options_.spin_iterations; ++k) {
      if (queued_.load(std::memory_order_relaxed) > 0) {
        return true;
      }
      if (stopping_.load(std::memory_order_relaxed)) {
        return false;
      }
      // Yield periodically so spinning workers do not starve other threads
      // when the machine is oversubscribed.
      if ((k & 63U) == 63U) {
        std::this_thread::yield();
      } else {
        cpu_relax();
      }
    }
    return false;
  }

  void worker_loop(std::size_t index) {
    tls_worker_pool = owner_;
    tls_worker_index = index;
    auto& counters = workers_[index].counters;
    for (;;) {
      Task task;
      bool stolen = false;
      if (find_task(index, task, stolen)) {
        run_task(task, &counters);
        continue;
      }
      if (spin_for_work()) {
        continue;
      }
      std::unique_lock<std::mutex> lock(sleep_mutex_);
      sleeping_.fetch_add(1, std::memory_order_seq_cst);
      if (queued_.load(std::memory_order_seq_cst) == 0) {
        if (stopping_.load(std::memory_order_seq_cst)) {
          sleeping_.fetch_sub(1, std::memory_order_seq_cst);
          break;
        }
        relaxed_add(counters.sleeps);
        sleep_cv_.wait(lock, [this] {
          return queued_.load(std::memory_order_seq_cst) > 0 ||
                 stopping_.load(std::memory_order_seq_cst);
        });
      }
      sleeping_.fetch_sub(1, std::memory_order_seq_cst);
    }
    tls_worker_pool = nullptr;
  }

  ThreadPool* owner_;
  ThreadPoolOptions options_;
  std::vector<Worker> workers_;
  std::vector<std::thread> threads_;
  WorkQueue global_;

  // queued_: tasks pushed but not yet popped (incremented before the push).
  // pending_: tasks submitted but not yet finished.
  std::atomic<std::int64_t> queued_{0};
  std::atomic<std::int64_t> pending_{0};
  std::atomic<std::int64_t> sleeping_{0};
  std::atomic<std::int64_t> external_posters_{0};
  std::atomic<std::uint64_t> next_victim_{0};
  std::atomic<bool> stopping_{false};

  std::atomic<std::uint64_t> submitted_{0};
  std::atomic<std::uint64_t> helper_executed_{0};
  std::atomic<std::uint64_t> uncaught_{0};

  std::mutex sleep_mutex_;
  std::condition_variable sleep_cv_;
  std::mutex idle_mutex_;
  std::condition_variable idle_cv_;
  std::mutex shutdown_mutex_;
  bool joined_ = false;

  mutable std::mutex stats_mutex_;
  std::chrono::steady_clock::time_point start_time_;
};

namespace {
/// Upper bound on workers. Far above any real core count; it exists so that a
/// bad configuration value fails with a clear error instead of exhausting
/// the operating system's thread or memory limits.
constexpr std::size_t max_pool_threads = 4096;

ThreadPoolOptions normalize(ThreadPoolOptions options) {
  require(options.num_threads <= max_pool_threads, ErrorCode::invalid_argument,
          "ThreadPool: num_threads must be at most " + std::to_string(max_pool_threads));
  if (options.num_threads == 0) {
    options.num_threads = std::max(1U, std::thread::hardware_concurrency());
  }
  return options;
}
}  // namespace

ThreadPool::ThreadPool(ThreadPoolOptions options)
    : impl_(std::make_unique<Impl>(this, normalize(options))) {}

ThreadPool::~ThreadPool() {
  if (impl_) {
    impl_->shutdown();
  }
}

std::size_t ThreadPool::num_workers() const noexcept {
  return impl_->size();
}
SchedulerKind ThreadPool::scheduler() const noexcept {
  return impl_->scheduler();
}
void ThreadPool::post(Task task) {
  impl_->post(std::move(task));
}
bool ThreadPool::try_run_one() {
  return impl_->try_run_one();
}
void ThreadPool::wait_idle() {
  impl_->wait_idle();
}
void ThreadPool::shutdown() {
  impl_->shutdown();
}
bool ThreadPool::is_shutdown() const noexcept {
  return impl_->is_shutdown();
}
RuntimeStats ThreadPool::stats() const {
  return impl_->stats();
}
void ThreadPool::reset_stats() {
  impl_->reset_stats();
}
std::optional<std::size_t> ThreadPool::current_worker_index() const noexcept {
  return impl_->current_worker_index();
}
ThreadPool* ThreadPool::current() noexcept {
  return tls_worker_pool;
}
void ThreadPool::wait_for_work_or_done(const std::atomic<std::size_t>& outstanding) {
  impl_->wait_for_work_or_done(outstanding);
}
void ThreadPool::notify_waiters() {
  impl_->notify_waiters();
}
void ThreadPool::pass_on_wakeup() {
  impl_->pass_on_wakeup();
}

}  // namespace atlas::runtime
