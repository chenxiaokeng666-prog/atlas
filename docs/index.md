# Atlas documentation

Atlas is an open-source C++20 platform for parallel execution, memory management, numerical computing, graph processing and reproducible performance measurement on multicore CPUs.

!!! note "Release status"
    This documentation describes **Atlas v0.1.0**, the first release. Everything documented here is implemented and covered by tests. Planned features are marked as such and listed in `ROADMAP.md` in the repository root.

## Where to start

| I want to… | Go to |
|---|---|
| Build and install Atlas | [Installation](installation/index.md) |
| Write my first program | [Your first program](getting_started/first_program.md) |
| Parallelize loops and tasks | [Runtime tutorial](tutorials/runtime.md) |
| Solve sparse linear systems | [Numerical tutorial](tutorials/numerical.md) |
| Analyse graphs | [Graph tutorial](tutorials/graph.md) |
| Measure performance reproducibly | [Benchmarking tutorial](tutorials/benchmarking.md) |
| Understand the design | [Architecture overview](architecture/overview.md) |
| Look up a term | [Glossary](glossary.md) |
| Contribute | [Developer guide](contributing/index.md) |

## Modules

- **Core** — errors and results, configuration, logging, platform detection, RNG, JSON.
- **Runtime** — thread pool, task groups, parallel loops and reductions, task graphs.
- **Memory** — aligned allocation, block pools, arenas, buffer pools, tracking.
- **Compute** — dense and sparse linear algebra, CG and GMRES solvers.
- **Graph** — CSR and adjacency-list graphs, BFS, connected components, PageRank.
- **Profiling** — opt-in region timing, trace export, memory usage.
- **Backend** — execution backend interface (CPU implemented).
- **AtlasBench** — the benchmarking framework.
