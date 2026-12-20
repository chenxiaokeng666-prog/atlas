// degree_histogram: generate an R-MAT graph and print how many vertices have
// each out-degree (only degrees that occur are printed).

#include <iostream>
#include <numeric>

#include "atlas/atlas.hpp"

using namespace atlas;
using namespace atlas::graph;

int main() {
  const CsrGraph g = CsrGraph::from_edge_list(
      make_rmat(12, 16, 42), {.symmetrize = true, .remove_self_loops = true, .deduplicate = true});
  const auto hist = degree_histogram(g);
  std::cout << "R-MAT graph: " << g.num_vertices() << " vertices\n";
  std::cout << "degree vertices\n";
  for (std::size_t d = 0; d < hist.size(); ++d) {
    if (hist[d] != 0) {
      std::cout << d << ' ' << hist[d] << '\n';
    }
  }
  const auto total = std::accumulate(hist.begin(), hist.end(), std::size_t{0});
  std::cout << "total: " << total << '\n';
  return total == g.num_vertices() ? 0 : 1;
}
