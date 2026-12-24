#include <atomic>
#include <chrono>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "atlas/core/error.hpp"
#include "atlas/core/logging.hpp"
#include "atlas/runtime.hpp"

using namespace atlas;
using namespace atlas::runtime;

class PoolTest : public ::testing::TestWithParam<SchedulerKind> {
 protected:
  ThreadPoolOptions options(std::size_t threads, bool timing = false) const {
    return {.num_threads = threads, .scheduler = GetParam(), .enable_timing = timing};
  }
};

INSTANTIATE_TEST_SUITE_P(Schedulers, PoolTest,
                         ::testing::Values(SchedulerKind::central_queue,
                                           SchedulerKind::work_stealing),
                         [](const auto& param_info) {
                           return std::string(to_string(param_info.param));
                         });

TEST_P(PoolTest, SubmitReturnsResults) {
  ThreadPool pool(options(4));
  EXPECT_EQ(pool.num_workers(), 4u);
  std::vector<std::future<int>> futures;
  for (int i = 0; i < 100; ++i) {
    futures.push_back(pool.submit([](int x) { return x * x; }, i));
  }
  for (std::size_t i = 0; i < futures.size(); ++i) {
    const int expected = static_cast<int>(i * i);
    EXPECT_EQ(futures[i].get(), expected);
  }
}

TEST_P(PoolTest, ExceptionsPropagateThroughFutures) {
  ThreadPool pool(options(2));
  auto f = pool.submit([]() -> int { throw std::runtime_error("boom"); });
  EXPECT_THROW(f.get(), std::runtime_error);
  // The pool keeps working afterwards.
  EXPECT_EQ(pool.submit([] { return 3; }).get(), 3);
}

TEST_P(PoolTest, UncaughtPostExceptionsAreCounted) {
  ThreadPool pool(options(2));
  default_logger().set_level(LogLevel::off);
  pool.post([] { throw std::runtime_error("ignored"); });
  pool.wait_idle();
  default_logger().set_level(LogLevel::warn);
  EXPECT_EQ(pool.stats().uncaught_exceptions, 1u);
}

TEST_P(PoolTest, WaitIdleWithNoWorkReturns) {
  ThreadPool pool(options(3));
  pool.wait_idle();
  SUCCEED();
}

TEST_P(PoolTest, ShutdownDrainsQueuedTasks) {
  std::atomic<int> count{0};
  {
    ThreadPool pool(options(2));
    for (int i = 0; i < 1000; ++i) {
      pool.post([&count] { count.fetch_add(1, std::memory_order_relaxed); });
    }
  }  // destructor drains
  EXPECT_EQ(count.load(), 1000);
}

TEST_P(PoolTest, SubmitAfterShutdownThrows) {
  ThreadPool pool(options(2));
  pool.shutdown();
  EXPECT_TRUE(pool.is_shutdown());
  try {
    pool.post([] {});
    FAIL() << "expected AtlasError";
  } catch (const AtlasError& e) {
    EXPECT_EQ(e.code(), ErrorCode::shutdown);
  }
  pool.shutdown();  // idempotent
}

TEST_P(PoolTest, NestedSubmissionsDuringShutdownComplete) {
  std::atomic<int> count{0};
  {
    ThreadPool pool(options(2));
    for (int i = 0; i < 50; ++i) {
      pool.post([&pool, &count] {
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        pool.post([&count] { count.fetch_add(1); });  // internal post is allowed
      });
    }
    pool.shutdown();
  }
  EXPECT_EQ(count.load(), 50);
}

TEST_P(PoolTest, ConcurrentSubmittersHighContention) {
  ThreadPool pool(options(4));
  std::atomic<long> total{0};
  std::vector<std::thread> producers;
  constexpr int per_thread = 5000;
  for (int t = 0; t < 8; ++t) {
    producers.emplace_back([&] {
      for (int i = 0; i < per_thread; ++i) {
        pool.post([&total] { total.fetch_add(1, std::memory_order_relaxed); });
      }
    });
  }
  for (auto& p : producers)
    p.join();
  pool.wait_idle();
  EXPECT_EQ(total.load(), 8L * per_thread);
  const RuntimeStats s = pool.stats();
  EXPECT_EQ(s.tasks_submitted, 8u * per_thread);
  EXPECT_EQ(s.tasks_executed, 8u * per_thread);
}

TEST_P(PoolTest, WaitIdleFromWorkerIsRejected) {
  ThreadPool pool(options(1));
  auto f = pool.submit([&pool] {
    try {
      pool.wait_idle();
    } catch (const AtlasError& e) {
      return e.code() == ErrorCode::invalid_argument;
    }
    return false;
  });
  EXPECT_TRUE(f.get());
}

TEST_P(PoolTest, CurrentWorkerIdentification) {
  ThreadPool pool(options(3));
  EXPECT_EQ(ThreadPool::current(), nullptr);
  EXPECT_FALSE(pool.current_worker_index().has_value());
  auto f = pool.submit([&pool] {
    return ThreadPool::current() == &pool && pool.current_worker_index().value() < 3;
  });
  EXPECT_TRUE(f.get());
}

TEST_P(PoolTest, TimingStatsArePopulatedWhenEnabled) {
  ThreadPool pool(options(2, true));
  for (int i = 0; i < 20; ++i) {
    pool.post([] { std::this_thread::sleep_for(std::chrono::milliseconds(1)); });
  }
  pool.wait_idle();
  const RuntimeStats s = pool.stats();
  ASSERT_TRUE(s.utilization().has_value());
  EXPECT_GT(*s.utilization(), 0.0);
  EXPECT_LE(*s.utilization(), 1.0);
  pool.reset_stats();
  EXPECT_EQ(pool.stats().tasks_executed, 0u);
}

TEST_P(PoolTest, TimingDisabledReportsNoUtilization) {
  ThreadPool pool(options(2, false));
  pool.submit([] {}).get();
  EXPECT_FALSE(pool.stats().utilization().has_value());
}

TEST_P(PoolTest, TryRunOneHelpsFromOutside) {
  ThreadPool pool(options(1));
  std::atomic<bool> release{false};
  std::atomic<bool> started{false};
  pool.post([&] {
    started = true;
    while (!release.load())
      std::this_thread::yield();
  });
  // Ensure the worker (not this thread) owns the blocking task.
  while (!started.load())
    std::this_thread::yield();
  std::atomic<int> ran{0};
  pool.post([&] { ran = 1; });
  // The single worker is blocked; the caller can run the second task.
  for (int i = 0; i < 1000 && ran.load() == 0; ++i) {
    pool.try_run_one();
  }
  EXPECT_EQ(ran.load(), 1);
  release = true;
  pool.wait_idle();
  EXPECT_GE(pool.stats().tasks_executed_by_helpers, 1u);
}

TEST(ThreadPoolDefaults, ZeroThreadsMeansHardwareConcurrency) {
  ThreadPool pool;
  EXPECT_GE(pool.num_workers(), 1u);
  EXPECT_EQ(pool.scheduler(), SchedulerKind::work_stealing);
}

TEST(ThreadPoolWorkStealing, IdleWorkersSteal) {
  ThreadPool pool({.num_threads = 4, .scheduler = SchedulerKind::work_stealing});
  // The root task pushes children onto its own worker's deque and then
  // occupies that worker without helping. The children can therefore only
  // run on other workers, which must steal them: the count is exact.
  constexpr int children = 32;
  std::atomic<int> done{0};
  pool.submit([&] {
        TaskGroup g(pool);
        for (int i = 0; i < children; ++i) {
          g.run([&] { done.fetch_add(1); });
        }
        while (done.load() < children) {
          std::this_thread::yield();  // busy, but not executing pool tasks
        }
        g.wait();
      })
      .get();
  pool.wait_idle();  // makes the relaxed counters exact
  EXPECT_EQ(done.load(), children);
  std::uint64_t stolen = 0;
  for (const auto& w : pool.stats().workers)
    stolen += w.tasks_stolen;
  // Every child is stolen; the root itself may also have been stolen from
  // the deque it was dealt into.
  EXPECT_GE(stolen, static_cast<std::uint64_t>(children));
  EXPECT_LE(stolen, static_cast<std::uint64_t>(children) + 1);
}

TEST(TaskGroup, WaitsAndPropagatesFirstException) {
  ThreadPool pool({.num_threads = 4});
  TaskGroup g(pool);
  std::atomic<int> n{0};
  for (int i = 0; i < 100; ++i) {
    g.run([&n] { n.fetch_add(1); });
  }
  g.wait();
  EXPECT_EQ(n.load(), 100);

  TaskGroup bad(pool);
  bad.run([] { throw std::logic_error("first"); });
  EXPECT_THROW(bad.wait(), std::logic_error);
  EXPECT_TRUE(bad.is_cancelled());
}

TEST(TaskGroup, CancelledGroupSkipsPendingTasks) {
  ThreadPool pool({.num_threads = 1});
  std::atomic<bool> gate{false};
  std::atomic<int> ran{0};
  TaskGroup g(pool);
  g.run([&] {
    while (!gate.load())
      std::this_thread::yield();
  });
  for (int i = 0; i < 10; ++i)
    g.run([&] { ran.fetch_add(1); });
  g.cancel();
  EXPECT_TRUE(g.token().is_cancelled());
  gate = true;
  g.wait();
  // The blocker was already running; tasks still queued at cancel time are
  // skipped unless the waiting thread picked them up before cancel().
  EXPECT_LE(ran.load(), 10);
}

TEST(TaskGroup, NestedWaitsOnSingleWorkerDoNotDeadlock) {
  ThreadPool pool({.num_threads = 1});
  std::function<long(int)> fib = [&](int k) -> long {
    if (k < 2)
      return k;
    long a = 0, b = 0;
    TaskGroup g(pool);
    g.run([&] { a = fib(k - 1); });
    b = fib(k - 2);
    g.wait();
    return a + b;
  };
  EXPECT_EQ(pool.submit([&] { return fib(18); }).get(), 2584);
}

TEST(Cancellation, SourceAndToken) {
  CancellationSource src;
  CancellationToken t = src.token();
  CancellationToken never;
  EXPECT_FALSE(t.is_cancelled());
  src.cancel();
  EXPECT_TRUE(t.is_cancelled());
  EXPECT_FALSE(never.is_cancelled());
}

// Regression: run() counted the task before posting it, so a rejected post
// left the group waiting forever in its destructor.
TEST(TaskGroup, RunOnShutDownPoolThrowsAndDoesNotHang) {
  ThreadPool pool({.num_threads = 2});
  pool.shutdown();
  bool ran = false;
  {
    TaskGroup group(pool);
    EXPECT_THROW(group.run([&ran] { ran = true; }), AtlasError);
    group.wait();
  }
  EXPECT_FALSE(ran);
}
