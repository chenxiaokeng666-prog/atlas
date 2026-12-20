// Python bindings for Atlas (nanobind). Exposes the deterministic reductions,
// the iterative solvers and the graph algorithms on NumPy arrays. The Python
// package (atlas_hpc/__init__.py) adds SciPy sparse-matrix convenience.

#include <atlas/atlas.hpp>
#include <cstdint>
#include <memory>
#include <mutex>
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace nb = nanobind;
using namespace nb::literals;

namespace {

using atlas::compute::CsrMatrix;
using atlas::runtime::ExecutionPolicy;
using atlas::runtime::ThreadPool;
using atlas::runtime::ThreadPoolOptions;

template <class T>
using In1D = nb::ndarray<const T, nb::ndim<1>, nb::c_contig, nb::device::cpu>;
using Out1D = nb::ndarray<nb::numpy, double, nb::ndim<1>>;

// ---------------------------------------------------------------- thread pool

std::mutex g_pool_mutex;
std::unique_ptr<ThreadPool> g_pool;
std::size_t g_threads = 0;  // 0 = hardware concurrency

ThreadPool& pool() {
  std::lock_guard<std::mutex> lock(g_pool_mutex);
  if (!g_pool) {
    g_pool = std::make_unique<ThreadPool>(ThreadPoolOptions{.num_threads = g_threads});
  }
  return *g_pool;
}

void set_num_threads(std::size_t n) {
  std::lock_guard<std::mutex> lock(g_pool_mutex);
  g_threads = n;
  g_pool.reset();
}

std::size_t get_num_threads() {
  return pool().num_workers();
}

// ---------------------------------------------------------------- helpers

template <class T>
std::span<const T> span_of(const In1D<T>& a) {
  return {a.data(), a.shape(0)};
}

template <class T>
nb::ndarray<nb::numpy, T, nb::ndim<1>> to_np(std::vector<T> v) {
  auto* heap = new std::vector<T>(std::move(v));
  nb::capsule owner(heap, [](void* p) noexcept { delete static_cast<std::vector<T>*>(p); });
  return {heap->data(), {heap->size()}, owner};
}

Out1D to_numpy(std::vector<double> v) {
  return to_np<double>(std::move(v));
}

nb::ndarray<nb::numpy, std::int64_t, nb::ndim<1>> to_numpy_i64(const std::vector<std::uint32_t>& v,
                                                               std::uint32_t invalid) {
  auto* heap = new std::vector<std::int64_t>(v.size());
  for (std::size_t i = 0; i < v.size(); ++i) {
    (*heap)[i] = v[i] == invalid ? -1 : static_cast<std::int64_t>(v[i]);
  }
  nb::capsule owner(heap,
                    [](void* p) noexcept { delete static_cast<std::vector<std::int64_t>*>(p); });
  return {heap->data(), {heap->size()}, owner};
}

void check_same_length(std::size_t a, std::size_t b, const char* what) {
  if (a != b) {
    throw nb::value_error((std::string(what) + ": arrays must have the same length").c_str());
  }
}

CsrMatrix make_csr(std::size_t rows, std::size_t cols, const In1D<std::int64_t>& indptr,
                   const In1D<std::int64_t>& indices, const In1D<double>& data) {
  check_same_length(indices.shape(0), data.shape(0), "csr");
  std::vector<std::size_t> rp(indptr.shape(0)), ci(indices.shape(0));
  for (std::size_t i = 0; i < rp.size(); ++i) {
    if (indptr.data()[i] < 0)
      throw nb::value_error("csr: negative indptr");
    rp[i] = static_cast<std::size_t>(indptr.data()[i]);
  }
  for (std::size_t i = 0; i < ci.size(); ++i) {
    if (indices.data()[i] < 0)
      throw nb::value_error("csr: negative column index");
    ci[i] = static_cast<std::size_t>(indices.data()[i]);
  }
  std::vector<double> va(data.data(), data.data() + data.shape(0));
  return CsrMatrix(rows, cols, std::move(rp), std::move(ci), std::move(va));
}

atlas::graph::CsrGraph make_graph(std::size_t n, const In1D<std::int64_t>& src,
                                  const In1D<std::int64_t>& dst, bool symmetrize) {
  check_same_length(src.shape(0), dst.shape(0), "graph");
  if (n >= atlas::graph::invalid_vertex)
    throw nb::value_error("graph: too many vertices");
  atlas::graph::EdgeList el;
  el.num_vertices = static_cast<atlas::graph::vertex_t>(n);
  el.edges.reserve(src.shape(0));
  for (std::size_t i = 0; i < src.shape(0); ++i) {
    const auto u = src.data()[i], v = dst.data()[i];
    if (u < 0 || v < 0 || static_cast<std::size_t>(u) >= n || static_cast<std::size_t>(v) >= n) {
      throw nb::value_error("graph: edge endpoint out of range");
    }
    el.edges.emplace_back(static_cast<atlas::graph::vertex_t>(u),
                          static_cast<atlas::graph::vertex_t>(v));
  }
  atlas::graph::GraphBuildOptions opts;
  opts.symmetrize = symmetrize;
  return atlas::graph::CsrGraph::from_edge_list(el, opts);
}

nb::dict solve(bool use_gmres, std::size_t rows, std::size_t cols, const In1D<std::int64_t>& indptr,
               const In1D<std::int64_t>& indices, const In1D<double>& data, const In1D<double>& b,
               nb::object x0, double rtol, double atol, std::size_t maxiter, std::size_t restart,
               bool jacobi) {
  if (rows != cols)
    throw nb::value_error("solver: matrix must be square");
  check_same_length(rows, b.shape(0), "solver: b");
  const CsrMatrix a = make_csr(rows, cols, indptr, indices, data);
  auto* x = new std::vector<double>(rows, 0.0);
  nb::capsule owner(x, [](void* p) noexcept { delete static_cast<std::vector<double>*>(p); });
  if (!x0.is_none()) {
    auto init = nb::cast<In1D<double>>(x0);
    check_same_length(rows, init.shape(0), "solver: x0");
    std::copy(init.data(), init.data() + rows, x->begin());
  }
  atlas::compute::SolverOptions opt;
  opt.relative_tolerance = rtol;
  opt.absolute_tolerance = atol;
  opt.max_iterations = maxiter;
  opt.restart = restart;
  opt.record_history = true;
  std::unique_ptr<atlas::compute::JacobiPreconditioner> m;
  if (jacobi)
    m = std::make_unique<atlas::compute::JacobiPreconditioner>(a);
  atlas::compute::SolverReport rep;
  {
    nb::gil_scoped_release release;
    const ExecutionPolicy par(pool());
    const atlas::compute::CsrOperator op(a);
    rep = use_gmres ? atlas::compute::gmres(par, op, span_of(b), *x, opt, m.get())
                    : atlas::compute::conjugate_gradient(par, op, span_of(b), *x, opt, m.get());
  }
  nb::dict d;
  d["x"] = Out1D(x->data(), {x->size()}, owner);
  d["converged"] = rep.converged();
  const auto st = atlas::compute::to_string(rep.status);
  d["status"] = nb::str(st.data(), st.size());
  d["iterations"] = rep.iterations;
  d["residual_norm"] = rep.residual_norm;
  d["relative_residual"] = rep.relative_residual();
  d["history"] = to_numpy(rep.history);
  return d;
}

}  // namespace

NB_MODULE(_atlas, m) {
  m.doc() = "Atlas: deterministic parallel numerics (C++20) for NumPy.";
  m.attr("__atlas_version__") = ATLAS_VERSION_STRING;

  m.def("set_num_threads", &set_num_threads, "n"_a,
        "Set the number of worker threads (0 = all hardware threads).");
  m.def("get_num_threads", &get_num_threads, "Number of worker threads in use.");

  m.def(
      "sum",
      [](In1D<double> x) {
        nb::gil_scoped_release r;
        return atlas::compute::sum(ExecutionPolicy(pool()), span_of(x));
      },
      "x"_a, "Deterministic parallel sum: bitwise identical for any thread count.");
  m.def(
      "dot",
      [](In1D<double> x, In1D<double> y) {
        check_same_length(x.shape(0), y.shape(0), "dot");
        nb::gil_scoped_release r;
        return atlas::compute::dot(ExecutionPolicy(pool()), span_of(x), span_of(y));
      },
      "x"_a, "y"_a, "Deterministic parallel dot product.");
  m.def(
      "norm2",
      [](In1D<double> x) {
        nb::gil_scoped_release r;
        return atlas::compute::norm2(ExecutionPolicy(pool()), span_of(x));
      },
      "x"_a, "Deterministic parallel Euclidean norm.");

  m.def(
      "poisson_2d",
      [](std::size_t nx, std::size_t ny) {
        const CsrMatrix a = atlas::compute::poisson_2d(nx, ny);
        return nb::make_tuple(
            to_np(std::vector<std::int64_t>(a.row_ptr().begin(), a.row_ptr().end())),
            to_np(std::vector<std::int64_t>(a.col_idx().begin(), a.col_idx().end())),
            to_np(std::vector<double>(a.values().begin(), a.values().end())),
            nb::make_tuple(a.rows(), a.cols()));
      },
      "nx"_a, "ny"_a,
      "5-point 2-D Poisson matrix as raw CSR arrays (indptr, indices, data, shape).");

  m.def(
      "_cg",
      [](std::size_t rows, std::size_t cols, In1D<std::int64_t> indptr, In1D<std::int64_t> indices,
         In1D<double> data, In1D<double> b, nb::object x0, double rtol, double atol,
         std::size_t maxiter, bool jacobi) {
        return solve(false, rows, cols, indptr, indices, data, b, x0, rtol, atol, maxiter, 30,
                     jacobi);
      },
      "rows"_a, "cols"_a, "indptr"_a, "indices"_a, "data"_a, "b"_a, "x0"_a.none(), "rtol"_a,
      "atol"_a, "maxiter"_a, "jacobi"_a);
  m.def(
      "_gmres",
      [](std::size_t rows, std::size_t cols, In1D<std::int64_t> indptr, In1D<std::int64_t> indices,
         In1D<double> data, In1D<double> b, nb::object x0, double rtol, double atol,
         std::size_t maxiter, std::size_t restart, bool jacobi) {
        return solve(true, rows, cols, indptr, indices, data, b, x0, rtol, atol, maxiter, restart,
                     jacobi);
      },
      "rows"_a, "cols"_a, "indptr"_a, "indices"_a, "data"_a, "b"_a, "x0"_a.none(), "rtol"_a,
      "atol"_a, "maxiter"_a, "restart"_a, "jacobi"_a);

  m.def(
      "_bfs",
      [](std::size_t n, In1D<std::int64_t> src, In1D<std::int64_t> dst, std::int64_t source,
         bool directed) {
        const auto g = make_graph(n, src, dst, !directed);
        if (source < 0 || static_cast<std::size_t>(source) >= n)
          throw nb::index_error("bfs: source out of range");
        std::vector<atlas::graph::vertex_t> d;
        {
          nb::gil_scoped_release r;
          d = atlas::graph::bfs(ExecutionPolicy(pool()), g,
                                static_cast<atlas::graph::vertex_t>(source));
        }
        return to_numpy_i64(d, atlas::graph::invalid_vertex);
      },
      "n"_a, "src"_a, "dst"_a, "source"_a, "directed"_a);
  m.def(
      "_connected_components",
      [](std::size_t n, In1D<std::int64_t> src, In1D<std::int64_t> dst) {
        const auto g = make_graph(n, src, dst, true);
        std::vector<atlas::graph::vertex_t> labels;
        {
          nb::gil_scoped_release r;
          labels = atlas::graph::connected_components(ExecutionPolicy(pool()), g);
        }
        return to_numpy_i64(labels, atlas::graph::invalid_vertex);
      },
      "n"_a, "src"_a, "dst"_a);
  m.def(
      "_pagerank",
      [](std::size_t n, In1D<std::int64_t> src, In1D<std::int64_t> dst, double damping, double tol,
         std::size_t maxiter) {
        const auto g = make_graph(n, src, dst, false);
        atlas::graph::PageRankOptions o;
        o.damping = damping;
        o.tolerance = tol;
        o.max_iterations = maxiter;
        atlas::graph::PageRankResult res;
        {
          nb::gil_scoped_release r;
          res = atlas::graph::pagerank(ExecutionPolicy(pool()), g, o);
        }
        nb::dict d;
        d["ranks"] = to_numpy(std::move(res.ranks));
        d["iterations"] = res.iterations;
        d["converged"] = res.converged;
        return d;
      },
      "n"_a, "src"_a, "dst"_a, "damping"_a, "tol"_a, "maxiter"_a);

  // Atlas errors become Python exceptions with Atlas's message.
  nb::register_exception_translator([](const std::exception_ptr& p, void*) {
    try {
      std::rethrow_exception(p);
    } catch (const atlas::AtlasError& e) {
      PyErr_SetString(PyExc_ValueError, e.what());
    }
  });
}
