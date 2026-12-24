# Changelog

All notable changes to Atlas are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and Atlas uses [Semantic Versioning](https://semver.org/). Before 1.0.0, minor versions may contain breaking API changes; these are always listed under **Changed**.

## [Unreleased]

## [0.2.0] — 2026-12-23

### Added
- Two showcase examples: `dataflow` (a branching task-graph pipeline that writes a Perfetto trace) and `scientific` (sparse solvers checked against an exact solution and across thread counts).
- `research/university-kit/`: two lab exercises and a benchmark report template. A draft Conan 2 recipe in `packaging/conan/`.
- `atlas_hpc`, a Python package with sparse solvers, graph algorithms and deterministic parallel reductions. It is built from source (`python/README.md`) and is not on PyPI yet.
- `atlas-repro`, the Atlas Reproducibility Benchmark: checks whether Atlas, OpenMP and oneTBB give bitwise-identical results across thread counts and runs (sum, dot, conjugate gradient). CI fails if any Atlas result varies. See `research/reproducibility/`.
- `norm1` for vectors, a glossary page and an `atlas_hpc` tour script, from an outside contributor.
- Lock-free Chase–Lev work-stealing deques for worker-spawned tasks (ADR-0005, superseding ADR-0002). Fork–join is about 2× faster at 4–16 threads on the development laptop and 3.5× faster at 4 threads on a Linux CI runner (`reports/CHASE_LEV_DEQUES.md`).
- Stress test asserting that every task runs exactly once across deque growth and concurrent steals.
- On-demand Linux `perf` profiling workflow (`perf-profile.yml`); vcpkg overlay port `ports/atlas-hpc` tested in CI; quickstart, thread-safety guide and public roadmap.
- Growth operations documents (`ecosystem/growth/`).
- FetchContent support documented, with `examples/fetchcontent` built in CI on Linux, macOS and Windows.
- Line and branch coverage measured in CI (`coverage` job, HTML report artifact). First measurement: 93.4% lines, 88.2% branches (CI, Linux GCC 13); 94.5% / 88.9% locally on Windows GCC 14.
- API stability and support policies (`docs/policies/`).
- Strategy and v0.2.0 planning documents (`strategy/`).
- Tests for previously uncovered failure paths: solver breakdown on non-finite input, GMRES iteration limits, cancellation under every schedule, arena move-assignment.

### Changed
- Worker-spawned tasks no longer take a lock: owner push/pop is lock-free. Tasks posted from outside the pool go to a small locked inbox per worker. Existing public APIs are unchanged.
- Reports and audits moved from the repository root to `reports/`; planning records to `project/`.

### Fixed
- `ThreadPool::post` no longer leaves the pool unusable when queueing a task runs out of memory. Previously the pending-task count was not rolled back, so `wait_idle()` and `shutdown()` waited forever, and a task pushed to a worker's own deque leaked its captured state.
- `TaskGroup::run` no longer makes the group hang when the pool rejects the task, for example after `shutdown()`. The exception still reaches the caller.
- `TaskGraph::run` no longer uses freed memory when launching a root node throws while other nodes are running.
- A thread leaving `TaskGroup::wait()` no longer swallows a wake-up meant for newly queued work, which could leave that work waiting until the next submission.

## [0.1.0] — 2026-11-27

First release.

### Added (release-readiness phase)

- **Comparison suite `atlas-compare`** (`ATLAS_BUILD_COMPARE`, default OFF): verified benchmarks of Atlas against sequential C++, OpenMP, oneTBB, Eigen and a CBLAS library (OpenBLAS tested) for AXPY, reduction, SpMV, CG, GEMM, irregular loops, fork-join and task overhead. Missing libraries and unsupported comparisons are reported as *not performed*. `scripts/benchmark/run_comparison.py` / `compare_report.py` produce raw samples, ratios with bootstrap CIs and conservative verdicts.
- **Tests**: regression tests R-010…R-028, independent known-answer numerical references (published RNG vectors; NumPy/LAPACK-generated data), property-based tests with reported seeds, parser fuzz-lite, strict RFC 8259 JSON validator, opt-in long stress tests (`ATLAS_BUILD_STRESS_TESTS`, `stress` workflow).
- **CI** verified on Linux (GCC 13, Clang 18), Windows (MSVC), macOS (Apple Clang, macos-15), ASan+UBSan, TSan, clang-tidy, clang-format, docs, install-and-consume and benchmark smoke.
- `examples/consumer`: stand-alone project that consumes an installed Atlas, used by the CI install test.
- Parser fuzzing: libFuzzer targets, corpus-replay test, bounded `Fuzz` workflow. GitHub Actions pinned to commit SHAs.
- Release benchmark config and run; `run_benchmarks.py` rejects runs whose embedded commit differs from HEAD.
- Early evaluator program, known-limitations page, first-time developer guide, project/OWNER_DECISIONS.md, launch drafts.
- Prospective experiment E2 (registered before data collection), `reports/SECURITY_REVIEW.md`, `.github/dependabot.yml`.
- `ATLAS_MARCH_NATIVE` option; build configuration recorded in benchmark metadata.

### Fixed (each with a regression test shown to fail before the fix)

- Integer overflow in size computations (matrix element counts, arena and pool geometry, `allocate_array`, static-schedule block bounds, `ceil_div`).
- Pool thread-count request had no upper bound.
- `parallel_for` with cancellation: a token cancelled after the last chunk started no longer reports `cancelled` when no iteration was skipped; `parallel_reduce` no longer uses `std::vector<bool>` slots.
- Matrix Market, edge-list and config parsers: strict token grammar, locale independence, hex-float rejection (Apple libc++), CRLF/blank-line handling, header-size checks before allocation, BOM handling.
- `graph::is_symmetric` ignored edge multiplicity incorrectly; solvers now report breakdown on non-finite input; JSON writer rejects invalid UTF-8.
- ASan stack-use-after-scope in a benchmark case (found by CI).


### Added

- **Core**: `Error`, `AtlasError`, `Result<T>`, `Status`; INI-style `Config` with typed accessors and environment import; thread-safe `Logger`; `platform_info()` with CPU model, features (via CPUID on x86-64), memory and cache-line size; portable xoshiro256** `Rng`; streaming `JsonWriter`; `Stopwatch`; version and build information.
- **Runtime**: `ThreadPool` with work-stealing and central-queue schedulers, `submit()` futures, `post()`, `try_run_one()` helping, draining `shutdown()`, per-worker statistics and optional busy-time measurement; `TaskGroup` with exception propagation and cancellation; `CancellationSource`/`CancellationToken`; `parallel_for`, `parallel_for_range`, `parallel_reduce` (bitwise deterministic across thread counts), `parallel_transform`; static, dynamic, guided and recursive loop schedules with configurable grain; `TaskGraph` with cycle detection, dependency-driven execution, per-node timing and critical-path computation.
- **Memory**: `aligned_allocate`, `AlignedAllocator`, `aligned_vector`, `CachePadded`; `FixedBlockPool`; `Arena`; `BufferPool`; `TrackingResource` (`std::pmr`); `AllocationCounter`.
- **Compute**: vector operations; row-major `Matrix`, `gemv`, cache-blocked parallel `gemm`, reference GEMM, LU `solve_dense`; `CooMatrix`, `CsrMatrix`, `CscMatrix`, `spmv`; Matrix Market reader/writer; Conjugate Gradient, restarted GMRES(m), Jacobi preconditioner; matrix generators.
- **Graph**: `EdgeList`, `AdjacencyListGraph`, `CsrGraph`; sequential and parallel BFS; union-find and label-propagation connected components; PageRank; path/cycle/star/grid/Erdős–Rényi/R-MAT generators; edge-list I/O.
- **Profiling**: `Profiler` with `ScopedRegion`, JSON and Chrome trace export; `process_memory_usage()`; JSON reports for runtime and allocation statistics.
- **Backend**: `Backend` interface, `CpuBackend`, `create_backend()` (non-CPU kinds return `unsupported`).
- **AtlasBench**: benchmark registry, runner, statistics (median, percentiles, mean, stddev, CV), hardware/compiler metadata, CSV/JSON export, 22 workloads with per-case verification; `run_benchmarks.py`, `report.py`, `compare.py` (regression detection).
- Test suite (GoogleTest), examples executed by CTest, MkDocs documentation, static website, research infrastructure, GitHub Actions workflows, CMake package export.

### Fixed during development (guarded by tests)

- Steal counters were incremented after task execution, so statistics read right after a dependent task completed could miss them (now counted at acquisition).
- Matrix Market reader reserved memory based on the untrusted header (could throw `std::length_error` on crafted input).
- `TaskGroup::wait()` could sleep while stealable subtasks existed, serializing recursive work (regression test R-009).
- Stack-use-after-scope in `parallel_for` with dynamic/guided schedules (found by ASan in CI).
- The installed CMake package failed `find_package(Atlas COMPONENTS ...)` (component `_FOUND` variables were not set).
- Benchmark harness: measured work now runs inside a pool worker, so a thread count of p means exactly p executing threads.

### Performance

- Bounded spin-before-sleep for idle workers, round-robin injection of external submissions, and minimum chunk sizes for level-1/SpMV kernels; measured effect documented in `reports/PERFORMANCE_AUDIT.md`.
