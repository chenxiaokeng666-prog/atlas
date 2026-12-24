# Atlas

**C++20 parallel computing where the answer does not depend on the thread count.**

Sum the same 4,000,000 numbers in parallel on 1, 2, 4, 8 and 16 threads, five times each. How many different answers do you get?

| Method | Distinct results in 25 runs |
|---|---|
| **Atlas `parallel_reduce`** | **1** |
| oneTBB `parallel_deterministic_reduce` | 1 |
| OpenMP `reduction(+)`, static schedule | 10 |
| OpenMP `reduction(+)`, dynamic schedule | 20 |
| oneTBB `parallel_reduce` | 20 |

Measured on one Windows laptop with GCC 15. The differences are small (about 1e-13 relative), but they stop you from replaying a failing test exactly. In Atlas, repeatable reductions are the default, and the dot products, Conjugate Gradient, GMRES and PageRank are built on them. The guarantee covers the same binary on the same machine. [Method, raw bit patterns and how to run it yourself](research/reproducibility/README.md).

Around that, Atlas provides a work-stealing thread pool, task graphs, memory pools, sparse and dense linear algebra, graph algorithms and a benchmark harness, all for multicore CPUs.

> **Status: pre-1.0.** The latest release is v0.1.0; `main` contains the upcoming v0.2.0. APIs may change between 0.x minor versions. GPU and distributed execution are **not** implemented; see [ROADMAP.md](ROADMAP.md). Atlas is slower than specialized libraries on dense GEMM and task overhead; see the [performance report](reports/PERFORMANCE_REPORT.md).

## What is in Atlas

| Module | Provides |
|---|---|
| **Core** (`Atlas::core`) | `Error`/`Result`/`Status`, configuration files, logging, platform and CPU-feature detection, portable RNG, JSON writer |
| **Runtime** (`Atlas::runtime`) | Thread pool (work-stealing or central queue), futures, `TaskGroup`, cancellation, `parallel_for` / `parallel_reduce` / `parallel_transform` with static, dynamic, guided and recursive schedules, DAG `TaskGraph`, runtime statistics |
| **Memory** (`Atlas::memory`) | Aligned allocation and allocator, `FixedBlockPool`, `Arena`, `BufferPool`, allocation-tracking `std::pmr` resource, cache-line padding |
| **Compute** (`Atlas::compute`) | Vector ops, dense matrices, blocked GEMM, COO/CSR/CSC sparse matrices, SpMV, Matrix Market I/O, Conjugate Gradient, restarted GMRES, Jacobi preconditioner, LU solve |
| **Graph** (`Atlas::graph`) | Edge lists, adjacency lists, CSR graphs, BFS (sequential and parallel), connected components, PageRank, R-MAT and other generators, edge-list I/O |
| **Profiling** (`Atlas::profiling`) | Opt-in region profiler, Chrome/Perfetto trace export, process memory usage, JSON reports |
| **Backend** (`Atlas::backend`) | Backend interface with a CPU implementation (GPU backends are future work) |
| **AtlasBench** | Benchmark harness with warm-up, repetitions, percentiles, hardware metadata, CSV/JSON export, report generation and regression comparison |

## Quick start

Requirements: a C++20 compiler (GCC ≥ 11, Clang ≥ 15, or MSVC 19.3x), CMake ≥ 3.25, Ninja (recommended), Python 3.9+ for scripts. GoogleTest is fetched automatically (pinned by hash) when tests are enabled.

```sh
git clone https://github.com/lokeshyarlagadda473/atlas atlas && cd atlas
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Use it from your own CMake project without installing anything (FetchContent):

```cmake
include(FetchContent)
FetchContent_Declare(atlas GIT_REPOSITORY https://github.com/lokeshyarlagadda473/atlas.git GIT_TAG v0.1.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(atlas)
target_link_libraries(my_app PRIVATE Atlas::atlas)
```

Or install it and use `find_package`:

```sh
cmake --install build/release --prefix /path/to/install
```

```cmake
find_package(Atlas 0.1 REQUIRED)
target_link_libraries(my_app PRIVATE Atlas::atlas)   # or Atlas::runtime, Atlas::compute, ...
```

```cpp
#include <atlas/atlas.hpp>

int main() {
  atlas::runtime::ThreadPool pool;
  const atlas::runtime::ExecutionPolicy par(pool);

  auto a = atlas::compute::poisson_2d(256, 256);            // SPD sparse matrix
  atlas::compute::Vector b(a.rows(), 1.0), x(a.rows(), 0.0);
  auto report = atlas::compute::conjugate_gradient(par, atlas::compute::CsrOperator(a), b, x);
  return report.converged() ? 0 : 1;
}
```

New here? Start with the [project overview](docs/project_overview.md), the [first-time developer guide](docs/getting_started/first_time_developer.md) and the [known limitations](docs/known_limitations.md).

More: [Getting started](docs/getting_started/index.md) · [Tutorials](docs/tutorials/index.md) · [Architecture](docs/architecture/overview.md) · [Benchmarks](docs/performance/benchmarking.md) · [Examples](examples/)

## Repository layout

```
include/atlas/   public headers, one directory per module
src/             module implementations
tests/           unit, integration, numerical, concurrency, regression, fuzz, stress tests
examples/        runnable examples (built and executed by CTest)
benchmarks/      AtlasBench framework, workloads, configs, results
research/        research questions, experiment configs/scripts, reports
docs/            MkDocs documentation site (+ Doxygen API config)
website/         static project website (python website/build.py)
scripts/         build, test, benchmark, documentation and release helpers
reports/         performance, quality, security and research reports (evidence)
strategy/        product positioning, v0.2.0 plan, adoption and education plans
project/         task list, owner decisions, original spec and plan
cmake/           CMake modules and package configuration
.github/         CI workflows, issue and PR templates
```

## Performance claims

Atlas publishes only numbers it has measured, with the raw samples and machine metadata alongside ([benchmarks/results/](benchmarks/results/)). A first comparison against OpenMP, oneTBB, Eigen and OpenBLAS (one laptop, medium sizes) is in [reports/PERFORMANCE_REPORT.md](reports/PERFORMANCE_REPORT.md): Atlas is behind the specialised libraries on dense GEMM and on fork–join/task overhead, and comparable to hand-written OpenMP loops on loop-shaped workloads. Kokkos was not compared. Atlas makes no claim to outperform any of them in general.

## Try it and tell us

Atlas has not yet been used outside its founding team. If you can spend 2–4 hours installing it and trying one module, the [early evaluator program](docs/community/early_evaluators.md) explains what to do and how to report what you find, including what did not work.

## Contributing

Contributions are welcome; see [first contributions](docs/community/first_contributions.md) for starting points. Read [CONTRIBUTING.md](CONTRIBUTING.md), the [Code of Conduct](CODE_OF_CONDUCT.md) and [GOVERNANCE.md](GOVERNANCE.md). Report security issues privately as described in [SECURITY.md](SECURITY.md).

## License

Apache License 2.0 (see [LICENSE](LICENSE)). If you use Atlas in research, please cite it using [CITATION.cff](CITATION.cff).
