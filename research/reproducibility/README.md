# Atlas Reproducibility Benchmark

**Question:** if you run the same parallel computation twice, or on a different number of threads, do you get the same answer bit for bit?

For most parallel libraries the answer is no. Floating-point addition is not associative, so the result depends on the order partial sums are combined in, and that order changes with the thread count and with scheduling. The differences are tiny (about 1e-13 relative here), but they mean:
- a failing test can't be replayed exactly,
- results differ between a laptop and a cluster,
- iterative solvers can take a different number of iterations, and their small differences can grow,
- audits and regulated science can't show a result is exactly the one reported.

`atlas-repro` measures this directly. It runs each computation at several thread counts, several times each, and records the exact 64-bit pattern of every result.

## Running it

```sh
cmake -S . -B build/compare -DATLAS_BUILD_COMPARE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/compare --target atlas-repro
./build/compare/benchmarks/compare/atlas-repro --threads 1,2,4,8,16 --runs 5 --json out.json
```

OpenMP and oneTBB are optional. If either is missing it shows as "not built". The tool exits with status 1 if any Atlas result is not reproducible, and CI runs it on every push.

## Workloads

| Workload | What it computes |
|---|---|
| `sum` | Sum of 4,000,000 values spanning 16 orders of magnitude with mixed signs |
| `dot` | Dot product of two such vectors |
| `cg_poisson_160` | 200 iterations of textbook conjugate gradient on a 160×160 Poisson matrix. All libraries share the same algorithm and serial SpMV; only the dot products differ. The checksum of the solution is compared |

## Verdicts

- **REPRODUCIBLE:** one bit pattern across every run and every thread count.
- **varies with thread count:** stable when the thread count is fixed, but differs between thread counts.
- **varies run to run:** differs even between two runs with the same thread count.

## Results: Windows laptop, 16 hardware threads, GCC 15 (MinGW, libgomp), oneTBB 2023.2, Atlas 0.2.0

Thread counts 1, 2, 4, 8 and 16; 5 runs each, so 25 runs per row.

| Workload | Library | Method | Verdict | Distinct results | Max relative spread |
|---|---|---|---|---|---|
| sum | serial | left-to-right loop | **REPRODUCIBLE** | 1 | 0 |
| sum | Atlas | `runtime::parallel_reduce` | **REPRODUCIBLE** | 1 | 0 |
| sum | OpenMP | `reduction(+)`, static schedule | varies run to run | 10 | 1.8e-13 |
| sum | OpenMP | `reduction(+)`, dynamic schedule | varies run to run | 20 | 2.8e-13 |
| sum | oneTBB | `parallel_reduce` | varies run to run | 20 | 2.4e-13 |
| sum | oneTBB | `parallel_deterministic_reduce` | **REPRODUCIBLE** | 1 | 0 |
| dot | Atlas | `compute::dot` | **REPRODUCIBLE** | 1 | 0 |
| dot | OpenMP | `reduction(+)`, static schedule | varies run to run | 10 | 1.2e-13 |
| dot | oneTBB | `parallel_reduce` | varies run to run | 19 | 1.3e-13 |
| cg_poisson_160 | Atlas | dot via `parallel_reduce` | **REPRODUCIBLE** | 1 | 0 |
| cg_poisson_160 | OpenMP | dot via `reduction(+)` | varies run to run | 16 | 1.6e-13 |
| cg_poisson_160 | oneTBB | dot via `parallel_reduce` | varies run to run | 21 | 1.6e-13 |

Raw bit patterns: [results_laptop.json](results_laptop.json).

## Results: Linux CI runner (ubuntu-24.04, 4 vCPU, GCC, libgomp, system oneTBB)

Thread counts 1, 2, 3 and 4; 3 runs each; 1,000,000 values; 96×96 Poisson grid (CI run 50416775503).

| Workload | Library | Method | Verdict | Distinct results |
|---|---|---|---|---|
| sum | Atlas | `runtime::parallel_reduce` | **REPRODUCIBLE** | 1 |
| sum | OpenMP | `reduction(+)`, static schedule | varies with thread count | 4 |
| sum | OpenMP | `reduction(+)`, dynamic schedule | varies run to run | 10 |
| sum | oneTBB | `parallel_reduce` | varies run to run | 7 |
| sum | oneTBB | `parallel_deterministic_reduce` | **REPRODUCIBLE** | 1 |
| dot | Atlas | `compute::dot` | **REPRODUCIBLE** | 1 |
| dot | OpenMP | `reduction(+)`, static schedule | varies with thread count | 4 |
| dot | oneTBB | `parallel_reduce` | varies run to run | 9 |
| cg_poisson_96 | Atlas | dot via `parallel_reduce` | **REPRODUCIBLE** | 1 |
| cg_poisson_96 | OpenMP | dot via `reduction(+)` | varies run to run | 6 |
| cg_poisson_96 | oneTBB | dot via `parallel_reduce` | varies run to run | 8 |

On Linux, OpenMP with a static schedule was stable within each thread count for `sum` and `dot`, unlike on the Windows laptop. CG still varied between runs. CI repeats this check on every push.

## What this does and doesn't show

- **oneTBB can be reproducible too.** Its `parallel_deterministic_reduce` gives identical results, but you have to choose it explicitly for each reduction and pass a fixed grain size. In Atlas, determinism is the default for every reduction, and the solvers and graph algorithms are built on it.
- **OpenMP with a static schedule varied between runs** on this machine. The OpenMP standard doesn't fix the order in which per-thread partial sums are combined, and libgomp's order changes between runs. Other OpenMP runtimes may behave differently. Treat this as a measured fact about this setup, not a statement about every OpenMP implementation.
- **"Reproducible" here means the same binary on the same machine** across thread counts and runs. Different compilers, flags (e.g. `-ffast-math`, FMA contraction) or CPUs can still change results. Cross-machine reproducibility is a separate, harder goal; see ReproBLAS for an order-independent approach.
- **Determinism isn't free.** Atlas splits reductions into chunks of a fixed size whatever the thread count, which can cost some load balance. Speed is measured separately by `atlas-compare`.
- **Bitwise reproducibility isn't always needed.** For many solvers, results equal within a tolerance are enough. It matters most for debugging, regression testing, audited results, and comparing runs across machines of different sizes.

## Adding a library

Add a `measure(...)` call in `benchmarks/compare/main_repro.cpp` that computes the same workload with the new library and returns a `double`. Contributions for Kokkos, std::execution, Eigen and NumPy are welcome.
