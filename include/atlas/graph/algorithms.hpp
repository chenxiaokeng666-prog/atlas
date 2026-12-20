#pragma once

/// @file algorithms.hpp
/// Graph algorithms: breadth-first search, connected components, PageRank.

#include <cstddef>
#include <vector>

#include "atlas/core/error.hpp"
#include "atlas/graph/graph.hpp"
#include "atlas/runtime/parallel.hpp"

namespace atlas::graph {

using runtime::ExecutionPolicy;
using runtime::seq;

/// Sequential BFS from `source` on any GraphView. Returns hop distances;
/// unreachable vertices get invalid_vertex. O(V + E).
template <GraphView G>
[[nodiscard]] std::vector<vertex_t> bfs(const G& g, vertex_t source) {
  require(source < g.num_vertices(), ErrorCode::out_of_range, "bfs: source out of range");
  std::vector<vertex_t> dist(g.num_vertices(), invalid_vertex);
  std::vector<vertex_t> queue;
  queue.reserve(g.num_vertices());
  dist[source] = 0;
  queue.push_back(source);
  for (std::size_t head = 0; head < queue.size(); ++head) {
    const vertex_t u = queue[head];
    for (const vertex_t v : g.neighbors(u)) {
      if (dist[v] == invalid_vertex) {
        dist[v] = dist[u] + 1;
        queue.push_back(v);
      }
    }
  }
  return dist;
}

/// Level-synchronous parallel top-down BFS on a CSR graph. Each frontier is
/// expanded with parallel_for; vertices are claimed with an atomic
/// compare-and-swap, so each vertex enters exactly one frontier. Distances
/// are identical to bfs(). O(V + E) work, O(diameter) synchronization steps.
[[nodiscard]] std::vector<vertex_t> bfs(const ExecutionPolicy& policy, const CsrGraph& g,
                                        vertex_t source);

/// Connected components of an undirected graph via union-find (path
/// halving, union by smaller id). The graph must be symmetric for the
/// result to be meaningful; for a directed graph build it with
/// symmetrize = true to get weakly connected components. Each vertex is
/// labelled with the smallest vertex id in its component. O(E α(V)).
[[nodiscard]] std::vector<vertex_t> connected_components(const CsrGraph& g);

/// Parallel connected components by min-label propagation (iterate
/// label[v] = min(label[v], label[u]) over edges until no label changes).
/// Same labels as the sequential version. O(E * iterations); iterations are
/// bounded by the largest component diameter + 1.
[[nodiscard]] std::vector<vertex_t> connected_components(const ExecutionPolicy& policy,
                                                         const CsrGraph& g);

/// Number of distinct labels.
[[nodiscard]] std::size_t count_components(const std::vector<vertex_t>& labels);

struct PageRankOptions {
  double damping = 0.85;
  /// Stop when the L1 norm of the rank change is below this value.
  double tolerance = 1e-10;
  std::size_t max_iterations = 100;
};

struct PageRankResult {
  std::vector<double> ranks;  ///< sums to 1
  std::size_t iterations = 0;
  double final_delta = 0.0;  ///< L1 change in the last iteration
  bool converged = false;
};

/// PageRank by power iteration on a directed graph (pull formulation over
/// the transpose). Dangling vertices (out-degree 0) distribute their rank
/// uniformly. Each iteration is O(V + E); all reductions use
/// parallel_reduce, so results are bitwise identical for any thread count.
[[nodiscard]] PageRankResult pagerank(const ExecutionPolicy& policy, const CsrGraph& g,
                                      const PageRankOptions& options = {});

/// Out-degree histogram: result[d] is the number of vertices whose
/// out-degree is d. The result has max out-degree + 1 entries (empty for a
/// graph without vertices), and its values sum to the number of vertices.
/// For an undirected graph (built with symmetrize = true) this is the degree
/// histogram. O(V).
[[nodiscard]] std::vector<std::size_t> degree_histogram(const CsrGraph& g);

}  // namespace atlas::graph
