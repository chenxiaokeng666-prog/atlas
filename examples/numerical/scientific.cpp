// scientific: Atlas Scientific, a sparse solve that checks its own answer.
//
// Solves -laplace(u) = f on the unit square, with f chosen so that the exact
// solution is u = exp(x) sin(pi x) sin(pi y). It checks three things:
//   1. CG and GMRES converge;
//   2. the error against the exact solution falls about 4x when the grid
//      spacing halves (second-order accuracy);
//   3. the solution is bitwise identical for every thread count tried.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <numbers>

#include "atlas/atlas.hpp"

using namespace atlas;
using namespace atlas::compute;

namespace {

struct Problem {
  CsrMatrix a;
  Vector b;
  Vector exact;
};

// m x m interior points; the matrix is h^2 times the discrete operator.
Problem make_problem(std::size_t m) {
  const double h = 1.0 / static_cast<double>(m + 1);
  const double pi = std::numbers::pi;
  Problem p{poisson_2d(m, m), Vector(m * m, 0.0), Vector(m * m, 0.0)};
  for (std::size_t j = 0; j < m; ++j) {
    for (std::size_t i = 0; i < m; ++i) {
      const double x = static_cast<double>(i + 1) * h;
      const double y = static_cast<double>(j + 1) * h;
      const double scale = std::exp(x) * std::sin(pi * y);
      p.exact[j * m + i] = scale * std::sin(pi * x);
      p.b[j * m + i] =
          h * h * scale * ((2.0 * pi * pi - 1.0) * std::sin(pi * x) - 2.0 * pi * std::cos(pi * x));
    }
  }
  return p;
}

double max_error(const Vector& x, const Vector& exact) {
  double worst = 0.0;
  for (std::size_t i = 0; i < x.size(); ++i) {
    worst = std::max(worst, std::abs(x[i] - exact[i]));
  }
  return worst;
}

// Values of mixed size, so that the order of summation affects the last bits.
Vector rough_rhs(std::size_t n) {
  Vector b(n, 0.0);
  for (std::size_t i = 0; i < n; ++i) {
    b[i] = 1.0 / static_cast<double>(1 + i % 101);
  }
  return b;
}

}  // namespace

int main() {
  runtime::ThreadPool pool;
  const ExecutionPolicy par(pool);
  bool ok = true;

  std::cout << "   grid   CG iters   GMRES iters   max error   ratio\n";
  double previous = 0.0;
  for (const std::size_t m : {15U, 31U, 63U}) {
    const Problem p = make_problem(m);
    Vector x(p.b.size(), 0.0);
    Vector y(p.b.size(), 0.0);
    const auto cg =
        conjugate_gradient(par, CsrOperator(p.a), p.b, x, {.relative_tolerance = 1e-10});
    const auto gm = gmres(par, CsrOperator(p.a), p.b, y,
                          {.relative_tolerance = 1e-10, .max_iterations = 5000, .restart = 50});
    const double error = max_error(x, p.exact);
    const double ratio = previous > 0.0 ? previous / error : 0.0;
    std::cout << std::setw(4) << m << 'x' << std::left << std::setw(4) << m << std::right
              << std::setw(7) << cg.iterations << std::setw(14) << gm.iterations << std::setw(14)
              << std::setprecision(3) << error << std::setw(8);
    if (previous > 0.0) {
      std::cout << ratio << '\n';
      ok = ok && ratio > 3.8 && ratio < 4.2;
    } else {
      std::cout << '-' << '\n';
    }
    ok = ok && cg.converged() && gm.converged() && max_error(x, y) < 1e-7;
    previous = error;
  }

  const CsrMatrix a = poisson_2d(100, 100);
  const Vector b = rough_rhs(a.rows());
  Vector reference(b.size(), 0.0);
  const auto base = conjugate_gradient(ExecutionPolicy{}, CsrOperator(a), b, reference,
                                       {.relative_tolerance = 1e-10});
  ok = ok && base.converged();
  std::cout << "\n100x100 grid, CG: " << base.iterations << " iterations on one thread\n";
  for (const std::size_t threads : {1U, 2U, 4U, 8U}) {
    runtime::ThreadPool p({.num_threads = threads});
    Vector x(b.size(), 0.0);
    const auto run =
        conjugate_gradient(ExecutionPolicy(p), CsrOperator(a), b, x, {.relative_tolerance = 1e-10});
    const bool same = run.iterations == base.iterations &&
                      std::memcmp(x.data(), reference.data(), x.size() * sizeof(double)) == 0;
    std::cout << "  " << threads << " threads: " << (same ? "bitwise identical" : "DIFFERENT")
              << '\n';
    ok = ok && same;
  }
  std::cout << (ok ? "all checks passed\n" : "a check failed\n");
  return ok ? 0 : 1;
}
