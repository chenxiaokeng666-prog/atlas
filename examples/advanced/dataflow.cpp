// dataflow: Atlas DataFlow, a branching data pipeline built as a task graph.
//
//   load -> clean -> stats ------------> report
//                 -> histogram[0..k-1] -> merge -> report
//
// Synthetic sensor readings are generated, bad readings are removed, and the
// summary branches run in parallel. The program checks that the parallel run
// matches the sequential run exactly, then writes a Chrome/Perfetto trace.
//
// Usage: dataflow [readings] [trace.json]

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "atlas/atlas.hpp"

using namespace atlas;
using runtime::TaskGraph;

namespace {

constexpr std::size_t num_shards = 8;
constexpr std::size_t num_bins = 20;
using Histogram = std::array<std::uint64_t, num_bins>;

struct Results {
  std::size_t kept = 0;
  double mean = 0.0;
  Histogram histogram{};
  bool operator==(const Results&) const = default;
};

struct Pipeline {
  std::size_t count;
  std::vector<double> raw;
  std::vector<double> clean;
  std::array<Histogram, num_shards> shards{};
  Results results;
  std::string report;
  TaskGraph graph;

  explicit Pipeline(std::size_t n) : count(n) {
    const auto load = graph.add_task([this] { load_readings(); }, "load");
    const auto cleaning = graph.add_task([this] { remove_bad_readings(); }, "clean");
    const auto stats = graph.add_task([this] { compute_mean(); }, "stats");
    const auto merge = graph.add_task([this] { merge_shards(); }, "merge");
    const auto reporting = graph.add_task([this] { write_report(); }, "report");
    graph.add_dependency(load, cleaning);
    graph.add_dependency(cleaning, stats);
    for (std::size_t s = 0; s < num_shards; ++s) {
      const auto id =
          graph.add_task([this, s] { count_shard(s); }, "histogram " + std::to_string(s));
      graph.add_dependency(cleaning, id);
      graph.add_dependency(id, merge);
    }
    graph.add_dependency(stats, reporting);
    graph.add_dependency(merge, reporting);
  }

  void load_readings() {
    std::mt19937_64 rng(42);
    raw.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
      const double value = static_cast<double>(rng() >> 11) * 0x1.0p-53 * 100.0;
      raw[i] = i % 97 == 0 ? std::numeric_limits<double>::quiet_NaN() : value;
    }
  }

  void remove_bad_readings() {
    clean.reserve(raw.size());
    for (const double v : raw) {
      if (std::isfinite(v)) {
        clean.push_back(v);
      }
    }
    results.kept = clean.size();
  }

  void compute_mean() {
    double sum = 0.0;
    for (const double v : clean) {
      sum += v;
    }
    results.mean = clean.empty() ? 0.0 : sum / static_cast<double>(clean.size());
  }

  void count_shard(std::size_t s) {
    const std::size_t begin = clean.size() * s / num_shards;
    const std::size_t end = clean.size() * (s + 1) / num_shards;
    Histogram local{};
    for (std::size_t i = begin; i < end; ++i) {
      ++local[static_cast<std::size_t>(clean[i] / 100.0 * num_bins)];
    }
    shards[s] = local;
  }

  void merge_shards() {
    for (const auto& shard : shards) {
      for (std::size_t b = 0; b < num_bins; ++b) {
        results.histogram[b] += shard[b];
      }
    }
  }

  void write_report() {
    report = "kept " + std::to_string(results.kept) + " of " + std::to_string(count) +
             " readings, mean " + std::to_string(results.mean);
  }
};

double ms(std::chrono::nanoseconds t) {
  return std::chrono::duration<double, std::milli>(t).count();
}

// One "complete" event per task; open the file at https://ui.perfetto.dev.
void write_trace(std::ostream& out, const TaskGraph& graph, const runtime::GraphRunReport& run) {
  out << "{\"traceEvents\":[";
  for (std::size_t i = 0; i < run.nodes.size(); ++i) {
    const auto& t = run.nodes[i];
    const auto us = [](std::chrono::nanoseconds d) {
      return static_cast<double>(d.count()) / 1000.0;
    };
    const std::size_t lane = t.worker == runtime::NodeTiming::no_worker ? 0 : t.worker + 1;
    out << (i == 0 ? "" : ",") << "\n{\"name\":\"" << graph.name(i)
        << "\",\"ph\":\"X\",\"pid\":1,\"tid\":" << lane << ",\"ts\":" << us(t.start)
        << ",\"dur\":" << us(t.end - t.start) << '}';
  }
  out << "\n]}\n";
}

}  // namespace

int main(int argc, char** argv) {
  const std::size_t n = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 2'000'000;
  if (n == 0) {
    std::cerr << "usage: dataflow [readings > 0] [trace.json]\n";
    return 2;
  }

  Pipeline sequential(n);
  const auto seq = sequential.graph.run_sequential();

  runtime::ThreadPool pool;
  Pipeline parallel(n);
  const auto par = parallel.graph.run(pool);

  std::cout << parallel.report << '\n'
            << "tasks:         " << par.nodes_executed << '\n'
            << "sequential:    " << ms(seq.wall_time) << " ms\n"
            << "parallel:      " << ms(par.wall_time) << " ms on " << pool.num_workers()
            << " workers\n"
            << "critical path: " << ms(par.critical_path)
            << " ms (no number of threads can beat this)\n";

  if (argc > 2) {
    std::ofstream out(argv[2]);
    write_trace(out, parallel.graph, par);
    if (!out) {
      std::cerr << "cannot write " << argv[2] << '\n';
      return 1;
    }
    std::cout << "trace:         " << argv[2] << '\n';
  }

  if (!(parallel.results == sequential.results)) {
    std::cerr << "parallel and sequential results differ\n";
    return 1;
  }
  std::cout << "parallel and sequential results are identical\n";
}
