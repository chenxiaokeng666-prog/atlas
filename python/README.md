# atlas-hpc

**Deterministic parallel numerics for Python.** Parallel sums, dot products, sparse solvers and graph algorithms that give **bitwise-identical results for any number of threads**, so a result you compute on a laptop is exactly the one you get on a 64-core server.

Built on [Atlas](https://github.com/lokeshyarlagadda473/atlas), a C++20 work-stealing runtime. Pre-1.0 and CPU-only.

```python
import numpy as np
import atlas_hpc as ah

x = np.random.default_rng(0).standard_normal(10_000_000)
ah.sum(x), ah.dot(x, x), ah.norm2(x)      # same bits for any thread count

A = ah.poisson_2d(256, 256)               # scipy.sparse CSR
r = ah.cg(A, np.ones(A.shape[0]), rtol=1e-10, preconditioner="jacobi")
r.converged, r.iterations, r.x

edges = np.array([[0, 1], [1, 2], [3, 4]])
ah.bfs(5, edges, 0, directed=False)       # [0, 1, 2, -1, -1]
ah.connected_components(5, edges)
ah.pagerank(5, edges)

ah.set_num_threads(8)                     # 0 = all hardware threads
```

## Examples

[`examples/atlas_hpc_tour.py`](examples/atlas_hpc_tour.py) compares `ah.sum` with `numpy.sum` on 1-8 threads and prints the bit patterns, solves a `poisson_2d` system with `ah.cg` (optionally plotting the residual history with `--plot out.png`), and runs PageRank on a small edge list.

## Why bitwise reproducibility?

`numpy.sum` of the same array can give different last bits under different threading or BLAS builds, and OpenMP and oneTBB reductions can change from run to run. That breaks exact regression tests, makes failures hard to replay, and lets results drift between machines. The [Atlas Reproducibility Benchmark](https://github.com/lokeshyarlagadda473/atlas/tree/main/research/reproducibility) measures this.

Reproducibility is guaranteed for the same binary on the same machine, across thread counts and runs. Different CPUs or compilers can still differ.

## API

| Function | Description |
|---|---|
| `sum(x)`, `dot(x, y)`, `norm2(x)` | deterministic parallel reductions |
| `cg(A, b, x0=None, rtol, atol, maxiter, preconditioner=None\|"jacobi")` | conjugate gradient (SPD) |
| `gmres(A, b, x0=None, rtol, atol, maxiter, restart, preconditioner)` | restarted GMRES |
| `poisson_2d(nx, ny)` | test matrix |
| `bfs(n, edges, source, directed=True)` | hop distances, -1 if unreachable |
| `connected_components(n, edges)` | component labels |
| `pagerank(n, edges, damping, tol, maxiter)` | PageRank scores |
| `set_num_threads(n)`, `get_num_threads()` | thread pool size |

`A` can be a SciPy sparse matrix, a dense NumPy array, or a tuple `(indptr, indices, data, shape)`. Solvers return a `SolveResult` with `x`, `converged`, `status`, `iterations`, `residual_norm`, `relative_residual` and `history`.

## Building from source

```sh
pip install .            # from the repository root; needs a C++20 compiler and CMake
pip install ".[test]" && pytest python/tests
```

License: Apache-2.0.
