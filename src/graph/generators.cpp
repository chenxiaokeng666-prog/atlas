#include "atlas/graph/generators.hpp"

#include "atlas/core/error.hpp"
#include "atlas/core/random.hpp"
#include "atlas/core/types.hpp"

namespace atlas::graph {

EdgeList make_path(vertex_t n) {
  EdgeList list{n, {}};
  for (vertex_t v = 1; v < n; ++v) {
    list.edges.emplace_back(v - 1, v);
  }
  return list;
}

EdgeList make_cycle(vertex_t n) {
  EdgeList list = make_path(n);
  if (n > 2) {
    list.edges.emplace_back(n - 1, 0);
  }
  return list;
}

EdgeList make_star(vertex_t n) {
  EdgeList list{n, {}};
  for (vertex_t v = 1; v < n; ++v) {
    list.edges.emplace_back(0, v);
  }
  return list;
}

EdgeList make_complete(vertex_t n) {
  const std::uint64_t count = static_cast<std::uint64_t>(n) * (n > 0 ? n - 1 : 0) / 2;
  EdgeList list{n, {}};
  list.edges.reserve(static_cast<std::size_t>(count));
  for (vertex_t u = 0; u < n; ++u) {
    for (vertex_t v = u + 1; v < n; ++v) {
      list.edges.emplace_back(u, v);
    }
  }
  return list;
}

EdgeList make_grid_2d(vertex_t width, vertex_t height) {
  const std::uint64_t total = static_cast<std::uint64_t>(width) * height;
  require(total < invalid_vertex, ErrorCode::invalid_argument, "make_grid_2d: grid too large");
  EdgeList list{static_cast<vertex_t>(total), {}};
  for (vertex_t y = 0; y < height; ++y) {
    for (vertex_t x = 0; x < width; ++x) {
      const vertex_t v = y * width + x;
      if (x + 1 < width)
        list.edges.emplace_back(v, v + 1);
      if (y + 1 < height)
        list.edges.emplace_back(v, v + width);
    }
  }
  return list;
}

EdgeList make_erdos_renyi(vertex_t n, std::size_t m, std::uint64_t seed) {
  require(n > 0, ErrorCode::invalid_argument, "make_erdos_renyi: n must be positive");
  Rng rng(seed);
  EdgeList list{n, {}};
  list.edges.reserve(m);
  for (std::size_t i = 0; i < m; ++i) {
    const auto u = static_cast<vertex_t>(rng.uniform_below(n));
    const auto v = static_cast<vertex_t>(rng.uniform_below(n));
    list.edges.emplace_back(u, v);
  }
  return list;
}

EdgeList make_rmat(unsigned scale, std::size_t edge_factor, std::uint64_t seed, double a, double b,
                   double c) {
  require(scale >= 1 && scale <= 31, ErrorCode::invalid_argument, "make_rmat: scale must be 1..31");
  require(a >= 0 && b >= 0 && c >= 0 && a + b + c <= 1.0, ErrorCode::invalid_argument,
          "make_rmat: probabilities must be non-negative and sum to at most 1");
  const auto n = static_cast<vertex_t>(std::uint64_t{1} << scale);
  std::size_t m = 0;
  require(checked_mul(edge_factor, n, m), ErrorCode::invalid_argument,
          "make_rmat: edge_factor * 2^scale overflows");
  Rng rng(seed);
  EdgeList list{n, {}};
  list.edges.reserve(m);
  for (std::size_t e = 0; e < m; ++e) {
    vertex_t u = 0;
    vertex_t v = 0;
    for (unsigned level = 0; level < scale; ++level) {
      const double r = rng.uniform_double();
      const vertex_t bit = vertex_t{1} << (scale - 1 - level);
      if (r < a) {
        // top-left quadrant: no bits set
      } else if (r < a + b) {
        v |= bit;
      } else if (r < a + b + c) {
        u |= bit;
      } else {
        u |= bit;
        v |= bit;
      }
    }
    list.edges.emplace_back(u, v);
  }
  return list;
}

}  // namespace atlas::graph
