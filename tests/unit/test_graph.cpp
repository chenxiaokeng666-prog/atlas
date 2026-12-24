#include <cmath>
#include <numeric>
#include <set>
#include <sstream>
#include <utility>

#include <gtest/gtest.h>

#include "atlas/core/error.hpp"
#include "atlas/graph.hpp"

using namespace atlas;
using namespace atlas::graph;
using runtime::ExecutionPolicy;
using runtime::ThreadPool;

namespace {
const GraphBuildOptions undirected{.symmetrize = true};
}

TEST(CsrGraph, BuildsSortedAdjacency) {
  EdgeList e{4, {{0, 2}, {0, 1}, {2, 3}, {0, 1}, {3, 3}}};
  const CsrGraph g = CsrGraph::from_edge_list(e);
  EXPECT_EQ(g.num_vertices(), 4u);
  EXPECT_EQ(g.num_edges(), 5u);
  EXPECT_EQ(std::vector<vertex_t>(g.neighbors(0).begin(), g.neighbors(0).end()),
            (std::vector<vertex_t>{1, 1, 2}));
  const CsrGraph clean =
      CsrGraph::from_edge_list(e, {.remove_self_loops = true, .deduplicate = true});
  EXPECT_EQ(clean.num_edges(), 3u);
  EXPECT_EQ(clean.out_degree(3), 0u);
  const CsrGraph sym = CsrGraph::from_edge_list(
      e, {.symmetrize = true, .remove_self_loops = true, .deduplicate = true});
  EXPECT_TRUE(sym.is_symmetric());
  EXPECT_FALSE(clean.is_symmetric());
  EXPECT_GT(sym.memory_bytes(), 0u);
}

TEST(CsrGraph, ValidatesInput) {
  EXPECT_THROW(CsrGraph::from_edge_list(EdgeList{2, {{0, 2}}}), AtlasError);
  EXPECT_THROW(CsrGraph(2, {0, 1}, {0}), AtlasError);
  EXPECT_THROW(CsrGraph(2, {0, 1, 1}, {5}), AtlasError);
  EXPECT_NO_THROW(CsrGraph(2, {0, 1, 1}, {1}));
}

TEST(CsrGraph, TransposeReversesEdges) {
  const CsrGraph g = CsrGraph::from_edge_list(EdgeList{3, {{0, 1}, {0, 2}, {1, 2}}});
  const CsrGraph t = g.transpose();
  EXPECT_EQ(t.out_degree(2), 2u);
  EXPECT_EQ(t.neighbors(2)[0], 0u);
  EXPECT_EQ(t.neighbors(2)[1], 1u);
  EXPECT_EQ(t.out_degree(0), 0u);
}

TEST(AdjacencyList, MatchesCsr) {
  const EdgeList e = make_grid_2d(5, 4);
  const auto adj = AdjacencyListGraph::from_edge_list(e, undirected);
  const auto csr = CsrGraph::from_edge_list(e, undirected);
  EXPECT_EQ(adj.num_edges(), csr.num_edges());
  const CsrGraph back = adj.to_csr();
  EXPECT_EQ(std::vector<edge_t>(back.offsets().begin(), back.offsets().end()),
            std::vector<edge_t>(csr.offsets().begin(), csr.offsets().end()));
  AdjacencyListGraph g(3);
  g.add_undirected_edge(0, 1);
  g.add_undirected_edge(2, 2);
  EXPECT_EQ(g.num_edges(), 3u);
  EXPECT_THROW(g.add_edge(0, 3), AtlasError);
}

TEST(Bfs, PathAndGridDistances) {
  const CsrGraph path = CsrGraph::from_edge_list(make_path(10), undirected);
  const auto d = bfs(path, 3);
  EXPECT_EQ(d[0], 3u);
  EXPECT_EQ(d[9], 6u);
  const CsrGraph grid = CsrGraph::from_edge_list(make_grid_2d(7, 5), undirected);
  const auto dg = bfs(grid, 0);
  for (vertex_t y = 0; y < 5; ++y)
    for (vertex_t x = 0; x < 7; ++x)
      EXPECT_EQ(dg[y * 7 + x], x + y);  // Manhattan distance
  EXPECT_THROW((void)bfs(grid, 1000), AtlasError);
}

TEST(Bfs, UnreachableAndDirected) {
  const CsrGraph g = CsrGraph::from_edge_list(EdgeList{4, {{0, 1}, {2, 3}}});
  const auto d = bfs(g, 1);
  EXPECT_EQ(d[1], 0u);
  EXPECT_EQ(d[0], invalid_vertex);  // edges are directed
  EXPECT_EQ(d[3], invalid_vertex);
}

TEST(Bfs, ParallelMatchesSequentialOnRmat) {
  ThreadPool pool({.num_threads = 4});
  const CsrGraph g = CsrGraph::from_edge_list(make_rmat(14, 8, 1), undirected);
  const auto adj = AdjacencyListGraph::from_edge_list(make_rmat(14, 8, 1), undirected);
  const auto reference = bfs(g, 0);
  EXPECT_EQ(bfs(adj, 0), reference);
  EXPECT_EQ(bfs(runtime::seq, g, 0), reference);
  for (auto s : {runtime::Schedule::static_block, runtime::Schedule::dynamic,
                 runtime::Schedule::recursive}) {
    EXPECT_EQ(bfs(ExecutionPolicy(pool, {.schedule = s}), g, 0), reference);
  }
}

TEST(ConnectedComponents, LabelsAreComponentMinima) {
  // Components {0,1,2}, {3}, {4,5}; edge 5->4 is directed but treated as undirected.
  const CsrGraph g = CsrGraph::from_edge_list(EdgeList{6, {{2, 1}, {1, 0}, {5, 4}}});
  const std::vector<vertex_t> expected{0, 0, 0, 3, 4, 4};
  EXPECT_EQ(connected_components(g), expected);
  ThreadPool pool({.num_threads = 3});
  EXPECT_EQ(connected_components(ExecutionPolicy(pool), g), expected);
  EXPECT_EQ(count_components(expected), 3u);
}

TEST(ConnectedComponents, ParallelMatchesUnionFindOnRandomGraphs) {
  ThreadPool pool({.num_threads = 4});
  for (std::uint64_t seed : {1u, 2u, 3u}) {
    const CsrGraph g = CsrGraph::from_edge_list(make_erdos_renyi(5000, 4000, seed));
    EXPECT_EQ(
        connected_components(ExecutionPolicy(pool, {.schedule = runtime::Schedule::dynamic}), g),
        connected_components(g));
  }
}

TEST(PageRank, CycleIsUniform) {
  const CsrGraph g = CsrGraph::from_edge_list(make_cycle(10));
  const auto r = pagerank(runtime::seq, g);
  EXPECT_TRUE(r.converged);
  for (const double x : r.ranks)
    EXPECT_NEAR(x, 0.1, 1e-12);
}

TEST(PageRank, StarHasClosedForm) {
  // Undirected star with n vertices: hub rank h, leaves l = (1-h)/(n-1).
  // Stationarity: h = (1-d)/n + d (n-1) l ; solve and compare.
  const vertex_t n = 6;
  const double d = 0.85;
  const CsrGraph g = CsrGraph::from_edge_list(make_star(n), undirected);
  const auto r =
      pagerank(runtime::seq, g, {.damping = d, .tolerance = 1e-14, .max_iterations = 1000});
  ASSERT_TRUE(r.converged);
  const double nn = n;
  // h = (1-d)/n + d(1-h)  =>  h = ((1-d)/n + d) / (1 + d)
  const double hub = ((1.0 - d) / nn + d) / (1.0 + d);
  EXPECT_NEAR(r.ranks[0], hub, 1e-12);
  EXPECT_NEAR(std::accumulate(r.ranks.begin(), r.ranks.end(), 0.0), 1.0, 1e-12);
}

TEST(PageRank, DanglingNodesKeepMassAndParallelIsBitwiseEqual) {
  ThreadPool pool({.num_threads = 4});
  const CsrGraph g =
      CsrGraph::from_edge_list(make_rmat(12, 4, 7));  // directed, has dangling vertices
  const auto rs = pagerank(runtime::seq, g);
  const auto rp = pagerank(ExecutionPolicy(pool), g);
  EXPECT_NEAR(std::accumulate(rs.ranks.begin(), rs.ranks.end(), 0.0), 1.0, 1e-9);
  EXPECT_EQ(rs.ranks, rp.ranks);
  EXPECT_EQ(rs.iterations, rp.iterations);
  EXPECT_THROW((void)pagerank(runtime::seq, g, {.damping = 1.0}), AtlasError);
  EXPECT_TRUE(pagerank(runtime::seq, CsrGraph{}).converged);
}

TEST(Generators, SizesAndDeterminism) {
  EXPECT_EQ(make_path(5).edges.size(), 4u);
  EXPECT_EQ(make_cycle(5).edges.size(), 5u);
  EXPECT_EQ(make_star(5).edges.size(), 4u);
  EXPECT_EQ(make_grid_2d(3, 2).edges.size(), 7u);
  const auto a = make_rmat(10, 16, 99), b = make_rmat(10, 16, 99);
  EXPECT_EQ(a.num_vertices, 1024u);
  EXPECT_EQ(a.edges.size(), 16384u);
  EXPECT_EQ(a.edges, b.edges);
  EXPECT_NE(make_erdos_renyi(100, 50, 1).edges, make_erdos_renyi(100, 50, 2).edges);
  EXPECT_THROW((void)make_rmat(0, 1, 1), AtlasError);
}

TEST(DegreeHistogram, SumsToVertexCount) {
  EXPECT_TRUE(degree_histogram(CsrGraph{}).empty());

  const CsrGraph star = CsrGraph::from_edge_list(make_star(5), {.symmetrize = true});
  // Undirected star on 5 vertices: the centre has degree 4, the leaves degree 1.
  EXPECT_EQ(degree_histogram(star), (std::vector<std::size_t>{0, 4, 0, 0, 1}));

  for (const EdgeList& list : {make_path(7), make_cycle(9), make_grid_2d(4, 3),
                               make_rmat(8, 16, 5), make_erdos_renyi(50, 200, 3)}) {
    const CsrGraph g = CsrGraph::from_edge_list(
        list, {.symmetrize = true, .remove_self_loops = true, .deduplicate = true});
    const auto hist = degree_histogram(g);
    EXPECT_EQ(std::accumulate(hist.begin(), hist.end(), std::size_t{0}), g.num_vertices());
    for (vertex_t v = 0; v < g.num_vertices(); ++v) {
      ASSERT_LT(g.out_degree(v), hist.size());
    }
    std::size_t weighted = 0;
    for (std::size_t d = 0; d < hist.size(); ++d) {
      weighted += d * hist[d];
    }
    EXPECT_EQ(weighted, g.num_edges());
  }
}

TEST(Generators, CompleteGraph) {
  for (const vertex_t n : {vertex_t{0}, vertex_t{1}, vertex_t{2}, vertex_t{5}}) {
    const EdgeList list = make_complete(n);
    EXPECT_EQ(list.num_vertices, n);
    EXPECT_EQ(list.edges.size(), static_cast<std::size_t>(n) * (n > 0 ? n - 1 : 0) / 2) << "n=" << n;
    std::set<std::pair<vertex_t, vertex_t>> seen;
    for (const auto& e : list.edges) {
      EXPECT_NE(e.first, e.second) << "self-loop at " << e.first;
      EXPECT_LT(e.first, e.second);
      EXPECT_LT(e.second, n);
      EXPECT_TRUE(seen.insert({e.first, e.second}).second) << "duplicate edge";
    }
    if (n >= 1) {
      const CsrGraph g =
          CsrGraph::from_edge_list(list, GraphBuildOptions{.symmetrize = true});
      const auto labels = connected_components(g);
      ASSERT_EQ(labels.size(), n);
      EXPECT_EQ(std::set<vertex_t>(labels.begin(), labels.end()).size(), 1u) << "n=" << n;
      for (vertex_t v = 0; v < n; ++v) {
        EXPECT_EQ(g.out_degree(v), n - 1) << "n=" << n << " v=" << v;
      }
    }
  }
}

TEST(EdgeListIo, RoundTripAndErrors) {
  const EdgeList original = make_erdos_renyi(50, 100, 4);
  std::stringstream buffer;
  ASSERT_TRUE(write_edge_list(buffer, original).ok());
  auto read = read_edge_list(buffer);
  ASSERT_TRUE(read);
  EXPECT_EQ(read.value().num_vertices, original.num_vertices);
  EXPECT_EQ(read.value().edges, original.edges);
  std::istringstream isolated("# vertices: 10\n0 1\n");
  EXPECT_EQ(read_edge_list(isolated).value().num_vertices, 10u);
  std::istringstream bad("0 x\n");
  EXPECT_EQ(read_edge_list(bad).error().code(), ErrorCode::parse_error);
  std::istringstream inconsistent("# vertices: 1\n0 5\n");
  EXPECT_FALSE(read_edge_list(inconsistent));
}

TEST(EdgeListIo, ReadsCheckedInDataset) {
  auto e = read_edge_list(std::filesystem::path(ATLAS_TEST_DATA_DIR) / "two_triangles.edges");
  ASSERT_TRUE(e) << e.error().describe();
  const CsrGraph g = CsrGraph::from_edge_list(e.value(), undirected);
  EXPECT_EQ(count_components(connected_components(g)), 2u);
}
