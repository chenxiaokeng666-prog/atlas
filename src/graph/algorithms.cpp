#include "atlas/graph/algorithms.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <numeric>

namespace atlas::graph {
namespace {

/// Atomically lowers `target` to `value` if smaller. Returns true if lowered.
bool atomic_min(std::atomic<vertex_t>& target, vertex_t value) {
  vertex_t current = target.load(std::memory_order_relaxed);
  while (value < current) {
    if (target.compare_exchange_weak(current, value, std::memory_order_relaxed)) {
      return true;
    }
  }
  return false;
}

/// Chunks used to split a frontier: enough for load balance, few enough to
/// keep per-chunk output buffers cheap.
std::size_t frontier_chunks(const ExecutionPolicy& policy, std::size_t frontier_size) {
  if (!policy.is_parallel()) {
    return 1;
  }
  return std::max<std::size_t>(1, std::min(frontier_size, 8 * policy.concurrency()));
}

}  // namespace

std::vector<vertex_t> bfs(const ExecutionPolicy& policy, const CsrGraph& g, vertex_t source) {
  const vertex_t n = g.num_vertices();
  require(source < n, ErrorCode::out_of_range, "bfs: source out of range");
  std::vector<std::atomic<vertex_t>> dist(n);
  runtime::parallel_for(policy, 0, n, [&](std::size_t v) {
    dist[v].store(invalid_vertex, std::memory_order_relaxed);
  });
  dist[source].store(0, std::memory_order_relaxed);

  std::vector<vertex_t> frontier{source};
  std::vector<std::vector<vertex_t>> parts;
  vertex_t level = 0;
  const ExecutionPolicy chunked = policy.with_grain(1);
  while (!frontier.empty()) {
    const std::size_t chunks = frontier_chunks(policy, frontier.size());
    parts.assign(chunks, {});
    const vertex_t next_level = level + 1;
    runtime::parallel_for(chunked, 0, chunks, [&](std::size_t c) {
      const std::size_t b = frontier.size() * c / chunks;
      const std::size_t e = frontier.size() * (c + 1) / chunks;
      auto& out = parts[c];
      for (std::size_t i = b; i < e; ++i) {
        for (const vertex_t v : g.neighbors(frontier[i])) {
          if (dist[v].load(std::memory_order_relaxed) != invalid_vertex) {
            continue;
          }
          vertex_t expected = invalid_vertex;
          if (dist[v].compare_exchange_strong(expected, next_level, std::memory_order_relaxed)) {
            out.push_back(v);
          }
        }
      }
    });
    frontier.clear();
    for (const auto& part : parts) {
      frontier.insert(frontier.end(), part.begin(), part.end());
    }
    level = next_level;
  }

  std::vector<vertex_t> result(n);
  runtime::parallel_for(
      policy, 0, n, [&](std::size_t v) { result[v] = dist[v].load(std::memory_order_relaxed); });
  return result;
}

std::vector<vertex_t> connected_components(const CsrGraph& g) {
  const vertex_t n = g.num_vertices();
  std::vector<vertex_t> parent(n);
  std::iota(parent.begin(), parent.end(), vertex_t{0});
  auto find = [&](vertex_t v) {
    while (parent[v] != v) {
      parent[v] = parent[parent[v]];  // path halving
      v = parent[v];
    }
    return v;
  };
  for (vertex_t u = 0; u < n; ++u) {
    for (const vertex_t v : g.neighbors(u)) {
      const vertex_t ru = find(u);
      const vertex_t rv = find(v);
      if (ru < rv) {
        parent[rv] = ru;  // the root of every set is its minimum id
      } else if (rv < ru) {
        parent[ru] = rv;
      }
    }
  }
  std::vector<vertex_t> labels(n);
  for (vertex_t v = 0; v < n; ++v) {
    labels[v] = find(v);
  }
  return labels;
}

std::vector<vertex_t> connected_components(const ExecutionPolicy& policy, const CsrGraph& g) {
  const vertex_t n = g.num_vertices();
  std::vector<std::atomic<vertex_t>> labels(n);
  runtime::parallel_for(policy, 0, n, [&](std::size_t v) {
    labels[v].store(static_cast<vertex_t>(v), std::memory_order_relaxed);
  });
  // Edges are treated as undirected: each edge lowers the larger endpoint
  // label to the smaller one, so this yields weakly connected components
  // even for directed input, matching the union-find version.
  for (;;) {
    std::atomic<bool> changed{false};
    runtime::parallel_for_range(policy, 0, n, [&](std::size_t b, std::size_t e) {
      bool local_change = false;
      for (std::size_t u = b; u < e; ++u) {
        for (const vertex_t v : g.neighbors(static_cast<vertex_t>(u))) {
          const vertex_t lu = labels[u].load(std::memory_order_relaxed);
          const vertex_t lv = labels[v].load(std::memory_order_relaxed);
          if (lu < lv) {
            local_change |= atomic_min(labels[v], lu);
          } else if (lv < lu) {
            local_change |= atomic_min(labels[u], lv);
          }
        }
      }
      if (local_change) {
        changed.store(true, std::memory_order_relaxed);
      }
    });
    if (!changed.load()) {
      break;
    }
  }
  std::vector<vertex_t> result(n);
  for (vertex_t v = 0; v < n; ++v) {
    result[v] = labels[v].load(std::memory_order_relaxed);
  }
  return result;
}

std::size_t count_components(const std::vector<vertex_t>& labels) {
  std::size_t count = 0;
  for (std::size_t v = 0; v < labels.size(); ++v) {
    if (labels[v] == v) {
      ++count;  // labels are component minima, so each root labels itself
    }
  }
  return count;
}

PageRankResult pagerank(const ExecutionPolicy& policy, const CsrGraph& g,
                        const PageRankOptions& options) {
  require(options.damping >= 0.0 && options.damping < 1.0, ErrorCode::invalid_argument,
          "pagerank: damping must be in [0, 1)");
  require(options.tolerance >= 0.0, ErrorCode::invalid_argument, "pagerank: tolerance < 0");
  PageRankResult result;
  const vertex_t n = g.num_vertices();
  if (n == 0) {
    result.converged = true;
    return result;
  }
  const CsrGraph in = g.transpose();
  const double inv_n = 1.0 / static_cast<double>(n);
  const double d = options.damping;
  std::vector<double> rank(n, inv_n);
  std::vector<double> next(n, 0.0);
  std::vector<double> contrib(n, 0.0);

  for (std::size_t it = 1; it <= options.max_iterations; ++it) {
    runtime::parallel_for_range(policy, 0, n, [&](std::size_t b, std::size_t e) {
      for (std::size_t v = b; v < e; ++v) {
        const std::size_t deg = g.out_degree(static_cast<vertex_t>(v));
        contrib[v] = deg > 0 ? rank[v] / static_cast<double>(deg) : 0.0;
      }
    });
    const double dangling = runtime::parallel_reduce(
        policy, 0, n, 0.0,
        [&](std::size_t b, std::size_t e, double acc) {
          for (std::size_t v = b; v < e; ++v) {
            if (g.out_degree(static_cast<vertex_t>(v)) == 0) {
              acc += rank[v];
            }
          }
          return acc;
        },
        std::plus<>{});
    const double base = (1.0 - d) * inv_n + d * dangling * inv_n;
    runtime::parallel_for_range(policy, 0, n, [&](std::size_t b, std::size_t e) {
      for (std::size_t v = b; v < e; ++v) {
        double acc = 0.0;
        for (const vertex_t u : in.neighbors(static_cast<vertex_t>(v))) {
          acc += contrib[u];
        }
        next[v] = base + d * acc;
      }
    });
    const double delta = runtime::parallel_reduce(
        policy, 0, n, 0.0,
        [&](std::size_t b, std::size_t e, double acc) {
          for (std::size_t v = b; v < e; ++v) {
            acc += std::abs(next[v] - rank[v]);
          }
          return acc;
        },
        std::plus<>{});
    rank.swap(next);
    result.iterations = it;
    result.final_delta = delta;
    if (delta < options.tolerance) {
      result.converged = true;
      break;
    }
  }
  result.ranks = std::move(rank);
  return result;
}

std::vector<std::size_t> degree_histogram(const CsrGraph& g) {
  const vertex_t n = g.num_vertices();
  std::size_t max_degree = 0;
  for (vertex_t v = 0; v < n; ++v) {
    max_degree = std::max(max_degree, g.out_degree(v));
  }
  std::vector<std::size_t> hist(n == 0 ? 0 : max_degree + 1, 0);
  for (vertex_t v = 0; v < n; ++v) {
    ++hist[g.out_degree(v)];
  }
  return hist;
}

}  // namespace atlas::graph
