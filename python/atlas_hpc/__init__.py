"""atlas_hpc: deterministic parallel numerics for Python.

Every reduction gives bitwise-identical results for any number of threads,
so a computation can be reproduced exactly on a laptop or a 64-core server.

    >>> import numpy as np, atlas_hpc as ah
    >>> x = np.random.default_rng(0).standard_normal(1_000_000)
    >>> ah.sum(x) == ah.sum(x)          # always, for any set_num_threads()
    True
"""

from __future__ import annotations

import numpy as np

from . import _atlas
from ._atlas import dot, get_num_threads, norm2, set_num_threads

__version__ = "0.2.0"
__atlas_version__ = _atlas.__atlas_version__

__all__ = [
    "sum", "dot", "norm2", "set_num_threads", "get_num_threads",
    "poisson_2d", "cg", "gmres", "bfs", "connected_components", "pagerank",
    "SolveResult",
]


def _f64(a) -> np.ndarray:
    return np.ascontiguousarray(a, dtype=np.float64)


def _i64(a) -> np.ndarray:
    return np.ascontiguousarray(a, dtype=np.int64)


def sum(x) -> float:  # noqa: A001 - mirrors numpy naming
    """Deterministic parallel sum of a 1-D float64 array."""
    return _atlas.sum(_f64(x))


def poisson_2d(nx: int, ny: int):
    """5-point 2-D Poisson matrix. Returns a scipy.sparse.csr_matrix if SciPy
    is installed, else a tuple (indptr, indices, data, shape)."""
    indptr, indices, data, shape = _atlas.poisson_2d(nx, ny)
    try:
        import scipy.sparse as sp
    except ImportError:
        return indptr, indices, data, shape
    return sp.csr_matrix((data, indices, indptr), shape=shape)


class SolveResult(dict):
    """Solution and diagnostics: x, converged, status, iterations,
    residual_norm, relative_residual, history. Keys are also attributes."""

    __getattr__ = dict.__getitem__

    def __repr__(self) -> str:
        return (f"SolveResult(converged={self['converged']}, iterations={self['iterations']}, "
                f"relative_residual={self['relative_residual']:.3e})")


def _csr_parts(a):
    if isinstance(a, tuple) and len(a) == 4:
        indptr, indices, data, shape = a
    else:
        if not hasattr(a, "indptr"):
            try:
                import scipy.sparse as sp
                a = sp.csr_matrix(a)
            except ImportError as e:
                raise TypeError("A must be a scipy.sparse matrix or (indptr, indices, data, shape)") from e
        a = a.tocsr()
        indptr, indices, data, shape = a.indptr, a.indices, a.data, a.shape
    return int(shape[0]), int(shape[1]), _i64(indptr), _i64(indices), _f64(data)


def cg(A, b, x0=None, *, rtol: float = 1e-8, atol: float = 0.0, maxiter: int = 1000,
       preconditioner: str | None = None) -> SolveResult:
    """Conjugate gradient for symmetric positive definite A (CSR).

    preconditioner: None or "jacobi". Results are bitwise identical for any
    thread count."""
    rows, cols, ip, ix, d = _csr_parts(A)
    r = _atlas._cg(rows, cols, ip, ix, d, _f64(b), None if x0 is None else _f64(x0),
                   rtol, atol, maxiter, _jacobi(preconditioner))
    return SolveResult(r)


def gmres(A, b, x0=None, *, rtol: float = 1e-8, atol: float = 0.0, maxiter: int = 1000,
          restart: int = 30, preconditioner: str | None = None) -> SolveResult:
    """Restarted GMRES(restart) for general square A (CSR)."""
    rows, cols, ip, ix, d = _csr_parts(A)
    r = _atlas._gmres(rows, cols, ip, ix, d, _f64(b), None if x0 is None else _f64(x0),
                      rtol, atol, maxiter, restart, _jacobi(preconditioner))
    return SolveResult(r)


def _jacobi(p) -> bool:
    if p is None:
        return False
    if p == "jacobi":
        return True
    raise ValueError(f"unknown preconditioner {p!r}; use None or 'jacobi'")


def _edges(edges):
    e = np.asarray(edges)
    if e.ndim != 2 or e.shape[1] != 2:
        raise ValueError("edges must have shape (m, 2)")
    return _i64(e[:, 0]), _i64(e[:, 1])


def bfs(num_vertices: int, edges, source: int, *, directed: bool = True) -> np.ndarray:
    """Hop distances from source (-1 = unreachable). edges: (m, 2) array."""
    s, d = _edges(edges)
    return _atlas._bfs(num_vertices, s, d, source, directed)


def connected_components(num_vertices: int, edges) -> np.ndarray:
    """Component label per vertex (edges treated as undirected)."""
    s, d = _edges(edges)
    return _atlas._connected_components(num_vertices, s, d)


def pagerank(num_vertices: int, edges, *, damping: float = 0.85, tol: float = 1e-10,
             maxiter: int = 100) -> np.ndarray:
    """PageRank scores (sum to 1); deterministic for any thread count."""
    s, d = _edges(edges)
    return _atlas._pagerank(num_vertices, s, d, damping, tol, maxiter)["ranks"]
