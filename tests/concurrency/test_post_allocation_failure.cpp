// ThreadPool::post must stay consistent when queueing a task runs out of
// memory: the exception reaches the caller, the task's captured state is
// destroyed, and wait_idle() and shutdown() still return.
//
// This file replaces the global allocation functions, so it is its own test
// executable. Failures are injected per thread and only above a size
// threshold, so that growing a queue fails but small allocations succeed.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

#include "atlas/atlas.hpp"

namespace {
constexpr std::size_t never = static_cast<std::size_t>(-1);
thread_local std::size_t fail_at_or_above = never;
thread_local int allocations_until_failure = -1;  // -1: do not fail

void* checked_alloc(std::size_t size) {
  if (size >= fail_at_or_above ||
      (allocations_until_failure >= 0 && allocations_until_failure-- == 0)) {
    throw std::bad_alloc();
  }
  if (void* p = std::malloc(size == 0 ? 1 : size)) {
    return p;
  }
  throw std::bad_alloc();
}

struct FailAllocations {
  explicit FailAllocations(std::size_t threshold) { fail_at_or_above = threshold; }
  ~FailAllocations() { fail_at_or_above = never; }
  FailAllocations(const FailAllocations&) = delete;
  FailAllocations& operator=(const FailAllocations&) = delete;
};
}  // namespace

void* operator new(std::size_t size) {
  return checked_alloc(size);
}
void* operator new[](std::size_t size) {
  return checked_alloc(size);
}
// The nothrow forms are replaced too, because the C++ library may pair them with
// the plain operator delete. AddressSanitizer reports a mismatch otherwise.
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
  return size >= fail_at_or_above ? nullptr : std::malloc(size == 0 ? 1 : size);
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  return size >= fail_at_or_above ? nullptr : std::malloc(size == 0 ? 1 : size);
}
void operator delete(void* p, const std::nothrow_t&) noexcept {
  std::free(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept {
  std::free(p);
}
void operator delete(void* p) noexcept {
  std::free(p);
}
void operator delete[](void* p) noexcept {
  std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
  std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept {
  std::free(p);
}

using atlas::runtime::SchedulerKind;
using atlas::runtime::Task;
using atlas::runtime::ThreadPool;

// A worker posts to its own deque until the deque has to grow past its
// initial 256 slots; that growth fails.
TEST(PostAllocationFailure, DequeGrowthFromWorker) {
  std::atomic<int> executed{0};
  std::atomic<int> accepted{0};
  std::atomic<bool> threw{false};
  const auto token = std::make_shared<int>(0);
  {
    ThreadPool pool({.num_threads = 1});
    pool.post(Task([&] {
      for (int i = 0; i < 1000 && !threw; ++i) {
        Task task([&executed, token] { ++executed; });
        const FailAllocations guard(2048);
        try {
          pool.post(std::move(task));
          ++accepted;
        } catch (const std::bad_alloc&) {
          threw = true;
        }
      }
    }));
    pool.wait_idle();
    EXPECT_TRUE(threw);
    EXPECT_EQ(accepted.load(), 256);
    EXPECT_EQ(executed.load(), accepted.load());
    EXPECT_EQ(pool.stats().tasks_submitted, static_cast<std::uint64_t>(accepted.load()) + 1);

    // The pool is still usable, including growth once memory is available.
    executed = 0;
    pool.post(Task([&] {
      for (int i = 0; i < 1000; ++i) {
        pool.post(Task([&executed] { ++executed; }));
      }
    }));
    pool.wait_idle();
    EXPECT_EQ(executed.load(), 1000);
  }
  EXPECT_EQ(token.use_count(), 1);  // no task leaked
}

// External posts go to a locked queue; shutdown() must not wait forever for a
// poster that left through an exception.
TEST(PostAllocationFailure, ExternalPost) {
  for (const auto kind : {SchedulerKind::work_stealing, SchedulerKind::central_queue}) {
    std::atomic<bool> release{false};
    std::atomic<int> executed{0};
    const auto token = std::make_shared<int>(0);
    int accepted = 0;
    bool threw = false;
    {
      ThreadPool pool({.num_threads = 1, .scheduler = kind});
      pool.post(Task([&] {
        while (!release) {
          std::this_thread::yield();
        }
      }));
      for (int i = 0; i < 100000 && !threw; ++i) {
        Task task([&executed, token] { ++executed; });
        const FailAllocations guard(64);
        try {
          pool.post(std::move(task));
          ++accepted;
        } catch (const std::bad_alloc&) {
          threw = true;
        }
      }
      release = true;
      pool.wait_idle();
      EXPECT_EQ(executed.load(), accepted);
    }
    EXPECT_TRUE(threw);
    EXPECT_EQ(token.use_count(), 1);
  }
}

// Fails each allocation made by TaskGraph::run() in turn. If a later root
// cannot be launched, roots that already run must still be able to launch their
// successors. A mistake here is a use-after-free, which AddressSanitizer reports.
TEST(PostAllocationFailure, TaskGraphLaunch) {
  bool completed = false;
  for (int k = 0; k < 200 && !completed; ++k) {
    ThreadPool pool({.num_threads = 2});
    std::atomic<int> root{0};
    std::atomic<int> successor{0};
    atlas::runtime::TaskGraph graph;
    const auto first = graph.add_task([&] {
      // The calling thread may run this node while it waits. Launching the
      // successor from here must not fail, so stop injecting on this thread.
      allocations_until_failure = -1;
      ++root;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    });
    graph.add_task([] {});
    const auto last = graph.add_task([&] { ++successor; });
    graph.add_dependency(first, last);
    allocations_until_failure = k;
    try {
      graph.run(pool);
      completed = true;
    } catch (const std::bad_alloc&) {
    }
    allocations_until_failure = -1;
    EXPECT_EQ(successor.load(), root.load()) << "failed allocation " << k;
  }
  EXPECT_TRUE(completed);
}
