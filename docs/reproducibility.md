# Reproducibility guarantees

This page states what Atlas guarantees about repeatable results, what it does not, and how each guarantee is checked.

## Guaranteed

These hold for **the same binary on the same machine**, with the same inputs and options.

| Guarantee | Applies to | Checked by |
|---|---|---|
| Bitwise-identical result for sequential execution and any number of threads | `parallel_reduce`, and everything built on it: `sum`, `dot`, `norm2`, CG, GMRES, PageRank | `atlas-repro` on every push (sum, dot, CG), plus unit tests |
| Bitwise-identical result from run to run | the same functions | `atlas-repro` on every push |
| Same distances and labels for any number of threads | `bfs`, `connected_components` | unit tests |
| Same generated data for the same seed | random vectors and graph generators | unit tests |

It works because `parallel_reduce` splits the range into partitions whose size depends only on the length of the range, never on the thread count, and combines the partial results from left to right. See [ADR-0003](architecture/decisions/0003-deterministic-reductions.md).

## Conditions

- **Grain size is part of the input.** Setting `ParallelOptions::grain` changes the partitions, so it can change the last bits. Keep it fixed when comparing runs.
- **Your callbacks must be deterministic.** The `chunk` and `combine` functions given to `parallel_reduce` must not depend on the thread, on time or on shared mutable state.
- **Time-based options are not covered.** Cancelling a computation part-way gives no guarantee about partial results.

## Not guaranteed

- **Scheduling order.** Which worker runs a task, and in what order independent tasks run, changes between runs. Tasks that write to shared state must synchronize, and their combined effect must not depend on order.
- **Different compilers, flags or CPUs.** Vector width, fused multiply-add and math-library differences can change the last bits. `ATLAS_MARCH_NATIVE=ON` can give different bits from a portable build. Atlas does not enable `-ffast-math`; enabling it yourself voids the guarantees above.
- **Different Atlas versions.** A release may change the default partitioning. Such a change is listed in the changelog.
- **Equality with other libraries.** The result can differ in the last bits from a plain loop, NumPy, OpenMP or a BLAS. It is not more accurate, only repeatable.
- **Timing.** Benchmark times vary. See [Benchmarking](performance/benchmarking.md) for how Atlas reports them.

## Check it yourself

```sh
cmake -S . -B build/compare -DATLAS_BUILD_COMPARE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/compare --target atlas-repro
./build/compare/benchmarks/compare/atlas-repro --threads 1,2,4,8 --runs 5
```

The tool prints how many distinct bit patterns each library produced, and exits with status 1 if any Atlas result varied. Results from two machines, including OpenMP and oneTBB, are in the [benchmark report](https://github.com/lokeshyarlagadda473/atlas/tree/main/research/reproducibility).

For results that must match across different machines, use an order-independent summation library such as ReproBLAS. Atlas does not provide that.
