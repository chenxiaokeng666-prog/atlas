// cg_residual_csv: solve a 2-D Poisson system with Conjugate Gradient and
// write the per-iteration residual history to a CSV file (iteration,residual).

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

#include "atlas/atlas.hpp"

using namespace atlas;
using namespace atlas::compute;

int main(int argc, char** argv) {
  const std::filesystem::path out_path =
      argc > 1 ? std::filesystem::path(argv[1])
               : (std::filesystem::temp_directory_path() / "atlas_cg_residuals.csv");

  runtime::ThreadPool pool;
  const ExecutionPolicy par(pool);

  const std::size_t nx = 64, ny = 64;
  const CsrMatrix a = poisson_2d(nx, ny);
  const Vector b(a.rows(), 1.0);
  Vector x(a.rows(), 0.0);

  const auto report = conjugate_gradient(par, CsrOperator(a), b, x,
                                         {.relative_tolerance = 1e-10, .record_history = true});
  if (!report.converged() || report.history.empty()) {
    std::cerr << "CG did not converge or recorded no residual history\n";
    return 1;
  }

  std::ofstream out(out_path);
  if (!out) {
    std::cerr << "Failed to open CSV output path: " << out_path << '\n';
    return 1;
  }

  out << "iteration,residual\n";
  out << std::scientific << std::setprecision(10);
  for (std::size_t i = 0; i < report.history.size(); ++i) {
    out << i << ',' << report.history[i] << '\n';
  }
  out.flush();
  if (!out) {
    std::cerr << "Failed while writing CSV to: " << out_path << '\n';
    return 1;
  }

  std::cout << "Wrote " << report.history.size() << " residual rows to " << out_path
            << " (iterations=" << report.iterations
            << ", relative_residual=" << report.relative_residual() << ")\n";
  return 0;
}
