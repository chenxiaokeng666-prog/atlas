#pragma once

/// @file generators.hpp
/// Deterministic synthetic graph generators. All return one direction per
/// undirected edge; build with GraphBuildOptions{.symmetrize = true} for an
/// undirected graph. A given seed yields the same graph on every platform.

#include <cstdint>

#include "atlas/graph/graph.hpp"

namespace atlas::graph {

/// 0-1-2-...-(n-1)
[[nodiscard]] EdgeList make_path(vertex_t n);
/// Path plus the edge (n-1, 0).
[[nodiscard]] EdgeList make_cycle(vertex_t n);
/// Edges (0, i) for i in 1..n-1.
[[nodiscard]] EdgeList make_star(vertex_t n);
/// Complete graph on n vertices: every pair (u, v) with u < v, so n(n-1)/2
/// undirected edges and no self-loops. Build with symmetrize = true for an
/// undirected graph.
[[nodiscard]] EdgeList make_complete(vertex_t n);
/// width x height 4-neighbour grid; vertex id = y * width + x.
[[nodiscard]] EdgeList make_grid_2d(vertex_t width, vertex_t height);
/// G(n, m): m edges with endpoints chosen uniformly (self-loops and
/// duplicates possible; remove them with GraphBuildOptions).
[[nodiscard]] EdgeList make_erdos_renyi(vertex_t n, std::size_t m, std::uint64_t seed);
/// R-MAT (Chakrabarti et al. 2004) with 2^scale vertices and
/// edge_factor * 2^scale edges; produces skewed, power-law-like degree
/// distributions typical of irregular workloads. Defaults follow Graph500.
[[nodiscard]] EdgeList make_rmat(unsigned scale, std::size_t edge_factor, std::uint64_t seed,
                                 double a = 0.57, double b = 0.19, double c = 0.19);

}  // namespace atlas::graph
