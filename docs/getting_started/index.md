# What is Atlas?

Atlas is a collection of C++20 libraries that share one execution model: work is expressed as tasks or data-parallel loops and executed by an Atlas `ThreadPool`. Numerical and graph algorithms take an `ExecutionPolicy` that says whether to run sequentially or on a pool, so the same call works in both modes.

```cpp
atlas::runtime::ThreadPool pool;                 // workers = hardware threads
atlas::runtime::ExecutionPolicy par(pool);       // parallel
auto& seq = atlas::runtime::seq;                 // sequential

double d1 = atlas::compute::dot(par, x, y);
double d2 = atlas::compute::dot(seq, x, y);      // d1 == d2, bitwise
```

## Key properties

- **Deterministic reductions.** `parallel_reduce` partitions work by problem size only, so sums, norms and dot products are bitwise identical for any thread count. Solvers built on them (CG, GMRES, PageRank) therefore produce identical iterates sequentially and in parallel.
- **Explicit concurrency guarantees.** Each runtime type documents which operations are thread-safe, how exceptions propagate, and what shutdown does.
- **Opt-in instrumentation.** Timing and profiling are off unless enabled.
- **Measured, not claimed.** Performance statements come from stored AtlasBench result files.

## What Atlas is not (yet)

Atlas v0.2.0 runs on CPUs only. It has no GPU backend, no distributed execution, no NUMA placement and no tuned BLAS. Its kernels are straightforward, readable implementations. They have not been compared against established libraries such as Eigen, oneTBB, Kokkos or MKL.

## Next steps

1. [Install Atlas](../installation/index.md)
2. [Write your first program](first_program.md)
3. Work through the [tutorials](../tutorials/index.md)
