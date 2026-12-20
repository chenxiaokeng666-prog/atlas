# 30 proposed contributor issues

These are proposals. **Ten were opened on 2026-12-20** (issues #8-#17): C-5, G-1, G-3, C-7, D-2, D-1, C-4 and G-5 from this list, plus two new ones (a Python example, #14, and adding Eigen to the reproducibility benchmark, #15). C-1, C-2 and G-4 turned out to be done already. The owner reviews each one, then opens it with the labels shown.

- **GFI** = `good first issue`, suitable for a newcomer.
- **HW** = `help wanted`, which needs experience or a design discussion.

Each issue lists its files, acceptance criteria and required tests in short form. Expand these into the issue template when opening.

## Runtime (6)

| # | Title | Files | Acceptance / tests | Label |
|---|---|---|---|---|
| R-1 | Add `ThreadPool` example that prints `RuntimeStats` after a work-stealing loop | `examples/runtime/`, `examples/CMakeLists.txt` | Builds in CI; output documented in the example header | GFI |
| R-2 | Expose `peak_queue_depth` in the `write_json(RuntimeStats)` output if missing; add a test | `src/profiling/reports.cpp`, `tests/unit/test_profiling_backend.cpp` | JSON contains the field; the validator test passes | GFI |
| R-3 | Benchmark the `spin_iterations` sweep (0, 256, 4096, 65536) on fork_join and document the results | `benchmarks/`, `docs/performance/` | Report with machine info; no default change without data | HW |
| R-4 | Model-check the Chase–Lev deque in isolation (GenMC or CDSChecker) on push/pop/steal litmus tests | new `tests/model/`, ADR-0005 | Checker passes; documented how to rerun | HW |
| R-5 | `TaskGroup::run` overload that accepts a `CancellationToken`; skip the task if cancelled | `include/atlas/runtime/task_group.hpp`, `src/runtime/task_group.cpp`, tests | A cancelled token means the task never runs; covered by a test | HW |
| R-6 | Document per-function thread-safety in the `thread_pool.hpp` doc comments, matching `docs/guides/thread_safety.md` | `include/atlas/runtime/thread_pool.hpp` | Docs build; no code change | GFI |

## Compute (7)

| # | Title | Files | Acceptance / tests | Label |
|---|---|---|---|---|
| C-1 | Add a Jacobi (diagonal) preconditioner example to `poisson_cg.cpp` | `examples/numerical/poisson_cg.cpp` | Prints iterations with and without the preconditioner | GFI |
| C-2 | `CsrMatrix::diagonal()` helper plus tests | `include/atlas/compute/sparse.hpp`, `src/compute/sparse.cpp`, `tests/numerical/test_sparse.cpp` | Correct on poisson_1d/2d and a random matrix; empty-matrix case | GFI |
| C-3 | Matrix Market reader: a clear error message for `complex` and `pattern` fields if unsupported | `src/compute/matrix_market.cpp`, `tests/numerical/test_sparse.cpp` | Test asserts the error code and message | GFI |
| C-4 | BiCGSTAB solver for non-symmetric systems | `compute/solvers.*`, tests | Converges on `convection_diffusion_1d`; breakdown detection; reference test | HW |
| C-5 | `norm1` vector operation (deterministic) plus tests | `compute/vector_ops.*`, `tests/numerical/` | Bit-identical across thread counts | GFI |
| C-6 | SpMV benchmark on a downloaded SuiteSparse matrix, documented | `benchmarks/`, docs | Script fetches the matrix and verifies its checksum; result documented with the machine | HW |
| C-7 | Example: write the CG residual history to CSV | `examples/numerical/` | CSV has one row per iteration | GFI |

## Graph (5)

| # | Title | Files | Acceptance / tests | Label |
|---|---|---|---|---|
| G-1 | Generator `make_complete(n)` plus tests | `graph/generators.*`, `tests/unit/test_graph.cpp` | Edge count is n(n−1)/2; symmetric | GFI |
| G-2 | Single-source shortest path (Dijkstra, sequential first) on weighted CSR | `graph/*`, tests | Matches brute force on random small graphs | HW |
| G-3 | Degree histogram utility plus example | `graph/algorithms.*`, `examples/graph/` | Histogram sums to the vertex count | GFI |
| G-4 | Edge-list reader: accept `#` and `%` comment lines (document which) | `src/graph/io.cpp`, `tests/unit/test_graph.cpp` | Tests for both comment styles | GFI |
| G-5 | Triangle counting (parallel) plus tests | `graph/*`, tests | Matches a known count on small graphs and R-MAT with a fixed seed | HW |

## Documentation (7)

| # | Title | Files | Acceptance / tests | Label |
|---|---|---|---|---|
| D-1 | Tutorial: "Your first parallel_for", for C++ developers new to parallelism | `docs/tutorials/` | Code compiles in CI (example file) | GFI |
| D-2 | Glossary page (work stealing, grain, deterministic reduction, CSR …) | `docs/` | Linked from the index; link check passes | GFI |
| D-3 | Add "common mistakes" to the thread-safety guide (e.g. capturing by reference in tasks) | `docs/guides/thread_safety.md` | Each mistake has a corrected snippet | GFI |
| D-4 | Lab 1 worksheet, "Parallel reductions you can trust" | `docs/tutorials/labs/` | Expected outputs included; a reviewer completes it | GFI |
| D-5 | Troubleshooting entries for MinGW, MSVC and macOS install errors seen by evaluators | `docs/troubleshooting.md` | Each entry has the error text and the fix | GFI |
| D-6 | API reference examples for `TaskGraph` | `include/atlas/runtime/task_graph.hpp` doc comments | Doxygen renders them | GFI |
| D-7 | Translate the quickstart (any language), with a native-speaker review | `docs/i18n/<lang>/` | Second reviewer approves | GFI |

## Ecosystem (5)

| # | Title | Files | Acceptance / tests | Label |
|---|---|---|---|---|
| E-1 | Spack recipe for `atlas-hpc` | PR to `spack/spack-packages` (plus a doc note here) | `spack install atlas-hpc` works; maintainers and license directives | HW |
| E-2 | Conan recipe | `conanfile.py` or conan-center PR | `conan create` passes on 2 OSes | HW |
| E-3 | GitHub template repo "atlas-starter" (FetchContent plus one example plus CI) | new repo (owner creates it) | "Use this template" project builds green | GFI |
| E-4 | CI: add a GCC 14 / Clang 19 matrix entry | `.github/workflows/ci.yml` | Job green | GFI |
| E-5 | CI: Linux ARM64 runner job | `.github/workflows/ci.yml` | Full test suite green on arm64 Linux | HW |
