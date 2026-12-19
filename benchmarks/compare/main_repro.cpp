// atlas-repro: the Atlas Reproducibility Benchmark.
//
// Runs the same floating-point computations with several parallel libraries,
// at several thread counts, several times each, and records the exact bit
// pattern of every result. A library is "reproducible" on a workload when
// every run at every thread count gives the same bits.
//
// This measures reproducibility, not speed. Libraries that are absent from
// the build are reported as "not built", never silently skipped.
//
// Usage: atlas-repro [--threads 1,2,4,8] [--runs 5] [--n 4000000]
//                    [--grid 160] [--json FILE] [--markdown FILE]

#include <atlas/atlas.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(_OPENMP)
#include <omp.h>
#endif
#if defined(ATLAS_HAVE_TBB)
#include <oneapi/tbb.h>
#endif

namespace {

using atlas::compute::CsrMatrix;
using atlas::runtime::ExecutionPolicy;
using atlas::runtime::ThreadPool;
using atlas::runtime::ThreadPoolOptions;

// ---------------------------------------------------------------- data

/// Values spanning ~16 orders of magnitude with mixed signs: the case where
/// summation order changes the last bits most visibly.
std::vector<double> make_wide_range(std::size_t n, std::uint64_t seed) {
  std::vector<double> v(n);
  std::uint64_t s = seed;
  for (auto& x : v) {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    const double u = static_cast<double>(s >> 11) * 0x1.0p-53;  // [0,1)
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    const double e = static_cast<double>(s >> 11) * 0x1.0p-53 * 16.0 - 8.0;
    x = (u - 0.5) * std::pow(10.0, e);
  }
  return v;
}

// ---------------------------------------------------------------- results

struct Outcome {
  std::string workload;
  std::string library;
  std::string method;
  bool built = true;
  // threads -> list of bit patterns (one per run)
  std::map<std::size_t, std::vector<std::uint64_t>> bits;
  std::map<std::size_t, double> value;  // first value per thread count

  [[nodiscard]] std::size_t distinct_total() const {
    std::set<std::uint64_t> all;
    for (const auto& [t, v] : bits) all.insert(v.begin(), v.end());
    return all.size();
  }
  [[nodiscard]] bool run_to_run_stable() const {
    for (const auto& [t, v] : bits)
      if (std::set<std::uint64_t>(v.begin(), v.end()).size() > 1) return false;
    return true;
  }
  [[nodiscard]] double max_rel_spread() const {
    double lo = INFINITY, hi = -INFINITY;
    for (const auto& [t, v] : bits)
      for (auto b : v) {
        const double d = std::bit_cast<double>(b);
        lo = std::min(lo, d);
        hi = std::max(hi, d);
      }
    const double mag = std::max(std::abs(lo), std::abs(hi));
    return mag > 0 ? (hi - lo) / mag : 0.0;
  }
  [[nodiscard]] std::string verdict() const {
    if (!built) return "not built";
    if (distinct_total() == 1) return "REPRODUCIBLE";
    if (run_to_run_stable()) return "varies with thread count";
    return "varies run to run";
  }
};

using Kernel = std::function<double(std::size_t threads)>;

Outcome measure(const std::string& workload, const std::string& library, const std::string& method,
                const std::vector<std::size_t>& threads, int runs, const Kernel& k) {
  Outcome o{workload, library, method};
  for (auto t : threads) {
    for (int r = 0; r < runs; ++r) {
      const double v = k(t);
      o.bits[t].push_back(std::bit_cast<std::uint64_t>(v));
      if (r == 0) o.value[t] = v;
    }
  }
  return o;
}

Outcome not_built(const std::string& workload, const std::string& library, const std::string& why) {
  Outcome o{workload, library, why};
  o.built = false;
  return o;
}

// ---------------------------------------------------------------- CG (shared textbook algorithm)

/// Unpreconditioned CG with a pluggable dot product, so that the only
/// difference between libraries is how reductions are computed.
template <class Dot, class Spmv>
double textbook_cg(const CsrMatrix& a, std::size_t iters, Dot&& dot, Spmv&& spmv) {
  const std::size_t n = a.rows();
  std::vector<double> x(n, 0.0), r(n, 1.0), p(n, 1.0), ap(n);
  double rr = dot(r, r);
  for (std::size_t it = 0; it < iters; ++it) {
    spmv(p, ap);
    const double alpha = rr / dot(p, ap);
    for (std::size_t i = 0; i < n; ++i) {
      x[i] += alpha * p[i];
      r[i] -= alpha * ap[i];
    }
    const double rr_new = dot(r, r);
    const double beta = rr_new / rr;
    rr = rr_new;
    for (std::size_t i = 0; i < n; ++i) p[i] = r[i] + beta * p[i];
  }
  double s = 0.0;  // fixed-order checksum of the solution
  for (double v : x) s += v;
  return s;
}

void serial_spmv(const CsrMatrix& a, const std::vector<double>& x, std::vector<double>& y) {
  const auto rp = a.row_ptr();
  const auto ci = a.col_idx();
  const auto va = a.values();
  for (std::size_t i = 0; i < a.rows(); ++i) {
    double s = 0.0;
    for (std::size_t k = rp[i]; k < rp[i + 1]; ++k) s += va[k] * x[ci[k]];
    y[i] = s;
  }
}

// ---------------------------------------------------------------- output

std::string hex(std::uint64_t b) {
  char buf[24];
  std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(b));
  return buf;
}

std::string to_json(const std::vector<Outcome>& out, const std::vector<std::size_t>& threads,
                    int runs, std::size_t n, std::size_t grid) {
  std::ostringstream j;
  j << "{\n  \"tool\": \"atlas-repro\",\n  \"atlas_version\": \"" << ATLAS_VERSION_STRING
    << "\",\n  \"hardware_threads\": " << std::thread::hardware_concurrency()
    << ",\n  \"runs_per_thread_count\": " << runs << ",\n  \"n\": " << n
    << ",\n  \"grid\": " << grid << ",\n  \"threads\": [";
  for (std::size_t i = 0; i < threads.size(); ++i) j << (i ? ", " : "") << threads[i];
  j << "],\n  \"results\": [\n";
  for (std::size_t i = 0; i < out.size(); ++i) {
    const auto& o = out[i];
    j << "    {\"workload\": \"" << o.workload << "\", \"library\": \"" << o.library
      << "\", \"method\": \"" << o.method << "\", \"verdict\": \"" << o.verdict() << "\"";
    if (o.built) {
      j << ", \"distinct_results\": " << o.distinct_total()
        << ", \"max_relative_spread\": " << o.max_rel_spread() << ", \"bits\": {";
      bool first = true;
      for (const auto& [t, v] : o.bits) {
        j << (first ? "" : ", ") << "\"" << t << "\": [";
        for (std::size_t k = 0; k < v.size(); ++k) j << (k ? ", " : "") << "\"" << hex(v[k]) << "\"";
        j << "]";
        first = false;
      }
      j << "}";
    }
    j << "}" << (i + 1 < out.size() ? "," : "") << "\n";
  }
  j << "  ]\n}\n";
  return j.str();
}

std::string to_markdown(const std::vector<Outcome>& out, const std::vector<std::size_t>& threads,
                        int runs) {
  std::ostringstream m;
  m << "| Workload | Library | Method | Verdict | Distinct results | Max relative spread |\n"
    << "|---|---|---|---|---|---|\n";
  for (const auto& o : out) {
    m << "| " << o.workload << " | " << o.library << " | " << o.method << " | ";
    if (!o.built) {
      m << "not built | – | – |\n";
      continue;
    }
    char spread[32];
    std::snprintf(spread, sizeof spread, "%.2e", o.max_rel_spread());
    m << (o.verdict() == "REPRODUCIBLE" ? "**REPRODUCIBLE**" : o.verdict()) << " | "
      << o.distinct_total() << " | " << spread << " |\n";
  }
  m << "\nThread counts: ";
  for (std::size_t i = 0; i < threads.size(); ++i) m << (i ? ", " : "") << threads[i];
  m << "; " << runs << " runs each. \"Distinct results\" counts different bit patterns across all "
    << threads.size() * static_cast<std::size_t>(runs) << " runs.\n";
  return m.str();
}

std::vector<std::size_t> parse_list(const std::string& s) {
  std::vector<std::size_t> v;
  std::stringstream ss(s);
  std::string tok;
  while (std::getline(ss, tok, ','))
    if (!tok.empty()) v.push_back(static_cast<std::size_t>(std::stoul(tok)));
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::size_t> threads{1, 2, 4, 8};
  int runs = 5;
  std::size_t n = 4'000'000;
  std::size_t grid = 160;
  std::size_t cg_iters = 200;
  std::string json_path, md_path;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) {
        std::fprintf(stderr, "missing value for %s\n", a.c_str());
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--threads") threads = parse_list(next());
    else if (a == "--runs") runs = std::stoi(next());
    else if (a == "--n") n = std::stoul(next());
    else if (a == "--grid") grid = std::stoul(next());
    else if (a == "--cg-iters") cg_iters = std::stoul(next());
    else if (a == "--json") json_path = next();
    else if (a == "--markdown") md_path = next();
    else if (a == "--help" || a == "-h") {
      std::puts("atlas-repro [--threads 1,2,4,8] [--runs 5] [--n N] [--grid G] [--cg-iters K]\n"
                "            [--json FILE] [--markdown FILE]");
      return 0;
    } else {
      std::fprintf(stderr, "unknown argument %s\n", a.c_str());
      return 2;
    }
  }
  if (threads.empty() || runs < 1) {
    std::fprintf(stderr, "need at least one thread count and one run\n");
    return 2;
  }

  const auto data = make_wide_range(n, 42);
  const auto other = make_wide_range(n, 7);
  const CsrMatrix poisson = atlas::compute::poisson_2d(grid, grid);
  std::vector<Outcome> out;

  // ---- sum -----------------------------------------------------------
  out.push_back(measure("sum", "serial", "left-to-right loop", threads, runs, [&](std::size_t) {
    double s = 0.0;
    for (double v : data) s += v;
    return s;
  }));
  out.push_back(measure("sum", "Atlas", "runtime::parallel_reduce", threads, runs,
                        [&](std::size_t t) {
                          ThreadPool pool(ThreadPoolOptions{.num_threads = t});
                          const ExecutionPolicy par(pool);
                          return atlas::runtime::parallel_reduce(
                              par, 0, data.size(), 0.0,
                              [&](std::size_t b, std::size_t e, double acc) {
                                for (std::size_t i = b; i < e; ++i) acc += data[i];
                                return acc;
                              },
                              [](double x, double y) { return x + y; });
                        }));
#if defined(_OPENMP)
  out.push_back(measure("sum", "OpenMP", "parallel for reduction(+) schedule(static)", threads, runs,
                        [&](std::size_t t) {
                          double s = 0.0;
                          const auto len = static_cast<long long>(data.size());
#pragma omp parallel for reduction(+ : s) schedule(static) num_threads(static_cast<int>(t))
                          for (long long i = 0; i < len; ++i) s += data[static_cast<std::size_t>(i)];
                          return s;
                        }));
  out.push_back(measure("sum", "OpenMP", "parallel for reduction(+) schedule(dynamic)", threads,
                        runs, [&](std::size_t t) {
                          double s = 0.0;
                          const auto len = static_cast<long long>(data.size());
#pragma omp parallel for reduction(+ : s) schedule(dynamic, 4096) num_threads(static_cast<int>(t))
                          for (long long i = 0; i < len; ++i) s += data[static_cast<std::size_t>(i)];
                          return s;
                        }));
#else
  out.push_back(not_built("sum", "OpenMP", "compiler without OpenMP"));
#endif
#if defined(ATLAS_HAVE_TBB)
  using Range = tbb::blocked_range<std::size_t>;
  auto tbb_body = [&](const Range& r, double acc) {
    for (std::size_t i = r.begin(); i < r.end(); ++i) acc += data[i];
    return acc;
  };
  out.push_back(measure("sum", "oneTBB", "parallel_reduce", threads, runs, [&](std::size_t t) {
    tbb::global_control gc(tbb::global_control::max_allowed_parallelism, t);
    return tbb::parallel_reduce(Range(0, data.size()), 0.0, tbb_body, std::plus<>());
  }));
  out.push_back(measure("sum", "oneTBB", "parallel_deterministic_reduce", threads, runs,
                        [&](std::size_t t) {
                          tbb::global_control gc(tbb::global_control::max_allowed_parallelism, t);
                          return tbb::parallel_deterministic_reduce(
                              Range(0, data.size(), 4096), 0.0, tbb_body, std::plus<>());
                        }));
#else
  out.push_back(not_built("sum", "oneTBB", "oneTBB not found"));
#endif

  // ---- dot -----------------------------------------------------------
  out.push_back(measure("dot", "Atlas", "compute::dot", threads, runs, [&](std::size_t t) {
    ThreadPool pool(ThreadPoolOptions{.num_threads = t});
    return atlas::compute::dot(ExecutionPolicy(pool), data, other);
  }));
#if defined(_OPENMP)
  out.push_back(measure("dot", "OpenMP", "parallel for reduction(+) schedule(static)", threads, runs,
                        [&](std::size_t t) {
                          double s = 0.0;
                          const auto len = static_cast<long long>(data.size());
#pragma omp parallel for reduction(+ : s) schedule(static) num_threads(static_cast<int>(t))
                          for (long long i = 0; i < len; ++i) {
                            const auto k = static_cast<std::size_t>(i);
                            s += data[k] * other[k];
                          }
                          return s;
                        }));
#endif
#if defined(ATLAS_HAVE_TBB)
  out.push_back(measure("dot", "oneTBB", "parallel_reduce", threads, runs, [&](std::size_t t) {
    tbb::global_control gc(tbb::global_control::max_allowed_parallelism, t);
    return tbb::parallel_reduce(
        Range(0, data.size()), 0.0,
        [&](const Range& r, double acc) {
          for (std::size_t i = r.begin(); i < r.end(); ++i) acc += data[i] * other[i];
          return acc;
        },
        std::plus<>());
  }));
#endif

  // ---- CG ------------------------------------------------------------
  const std::string cg_name = "cg_poisson_" + std::to_string(grid);
  auto spmv = [&](const std::vector<double>& x, std::vector<double>& y) { serial_spmv(poisson, x, y); };
  out.push_back(measure(cg_name, "Atlas", "textbook CG, dot via parallel_reduce", threads, runs,
                        [&](std::size_t t) {
                          ThreadPool pool(ThreadPoolOptions{.num_threads = t});
                          const ExecutionPolicy par(pool);
                          auto dot = [&](const std::vector<double>& a, const std::vector<double>& b) {
                            return atlas::compute::dot(par, a, b);
                          };
                          return textbook_cg(poisson, cg_iters, dot, spmv);
                        }));
#if defined(_OPENMP)
  out.push_back(measure(cg_name, "OpenMP", "textbook CG, dot via reduction(+)", threads, runs,
                        [&](std::size_t t) {
                          auto dot = [t](const std::vector<double>& a, const std::vector<double>& b) {
                            double s = 0.0;
                            const auto len = static_cast<long long>(a.size());
#pragma omp parallel for reduction(+ : s) schedule(static) num_threads(static_cast<int>(t))
                            for (long long i = 0; i < len; ++i) {
                              const auto k = static_cast<std::size_t>(i);
                              s += a[k] * b[k];
                            }
                            return s;
                          };
                          return textbook_cg(poisson, cg_iters, dot, spmv);
                        }));
#endif
#if defined(ATLAS_HAVE_TBB)
  out.push_back(measure(cg_name, "oneTBB", "textbook CG, dot via parallel_reduce", threads, runs,
                        [&](std::size_t t) {
                          tbb::global_control gc(tbb::global_control::max_allowed_parallelism, t);
                          auto dot = [](const std::vector<double>& a, const std::vector<double>& b) {
                            return tbb::parallel_reduce(
                                Range(0, a.size()), 0.0,
                                [&](const Range& r, double acc) {
                                  for (std::size_t i = r.begin(); i < r.end(); ++i) acc += a[i] * b[i];
                                  return acc;
                                },
                                std::plus<>());
                          };
                          return textbook_cg(poisson, cg_iters, dot, spmv);
                        }));
#endif

  // ---- report --------------------------------------------------------
  const std::string md = to_markdown(out, threads, runs);
  std::fputs(md.c_str(), stdout);
  if (!json_path.empty()) std::ofstream(json_path) << to_json(out, threads, runs, n, grid);
  if (!md_path.empty()) std::ofstream(md_path) << md;

  // Exit status: 1 if any Atlas result is not reproducible (it is a claim
  // the project makes, so a regression must fail CI).
  for (const auto& o : out)
    if (o.library == "Atlas" && o.built && o.distinct_total() != 1) {
      std::fprintf(stderr, "FAIL: Atlas %s is not reproducible\n", o.workload.c_str());
      return 1;
    }
  return 0;
}
