"""A short tour of atlas_hpc: deterministic sums, CG on a Poisson system, and PageRank.

Run after ``pip install .`` from the repository root::

    python python/examples/atlas_hpc_tour.py [--plot cg_residuals.png]

The plot is optional and needs matplotlib; without ``--plot`` the residual
history is printed as a small table instead.
"""

from __future__ import annotations

import argparse
import struct

import atlas_hpc as ah
import numpy as np


def bits(value: float) -> str:
    """The exact IEEE-754 bit pattern of a float, so equal bits are visible."""
    return struct.pack(">d", float(value)).hex()


def deterministic_sum(max_threads: int) -> None:
    print(f"1. ah.sum vs numpy.sum on 1..{max_threads} threads")
    x = np.random.default_rng(0).standard_normal(2_000_000)
    atlas_results, numpy_results = [], []
    for threads in range(1, max_threads + 1):
        ah.set_num_threads(threads)
        a, n = ah.sum(x), float(np.sum(x))
        atlas_results.append(bits(a))
        numpy_results.append(bits(n))
        print(f"   threads={threads}: ah.sum={a!r} [{bits(a)}]  numpy.sum={n!r} [{bits(n)}]")
    same = len(set(atlas_results)) == 1
    print(f"   ah.sum identical bits for every thread count: {same}")
    print(f"   distinct numpy.sum bit patterns: {len(set(numpy_results))}")
    if not same:
        raise SystemExit("ah.sum changed bits between thread counts")


def cg_poisson(plot: str | None) -> None:
    print("2. CG on a 2D Poisson system")
    ah.set_num_threads(0)
    A = ah.poisson_2d(64, 64)
    b = np.ones(A.shape[0])
    result = ah.cg(A, b, rtol=1e-10, preconditioner="jacobi")
    history = np.asarray(result.history, dtype=float)
    print(
        f"   n={A.shape[0]}, converged={result.converged}, iterations={result.iterations}, "
        f"relative residual={result.relative_residual:.3e}"
    )
    if plot:
        try:
            import matplotlib

            matplotlib.use("Agg")
            import matplotlib.pyplot as plt
        except ImportError:
            print("   matplotlib is not installed; printing the history instead")
        else:
            fig, ax = plt.subplots()
            ax.semilogy(np.arange(len(history)), history, marker=".")
            ax.set_xlabel("iteration")
            ax.set_ylabel("residual norm")
            ax.set_title("CG residual history (64x64 Poisson, Jacobi)")
            fig.savefig(plot, dpi=120, bbox_inches="tight")
            print(f"   residual history written to {plot}")
            return
    step = max(1, len(history) // 8)
    for i in range(0, len(history), step):
        print(f"   iter {i:4d}: residual {history[i]:.6e}")
    print(f"   iter {len(history) - 1:4d}: residual {history[-1]:.6e}")


def pagerank_small() -> None:
    print("3. PageRank on a small edge list")
    edges = np.array([[0, 1], [1, 2], [2, 0], [2, 3], [3, 4], [4, 3]])
    scores = np.asarray(ah.pagerank(5, edges))
    for v, s in enumerate(scores):
        print(f"   vertex {v}: {s:.6f}")
    print(f"   sum of scores: {scores.sum():.6f}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--plot", metavar="PNG", help="save the CG residual history plot")
    parser.add_argument("--max-threads", type=int, default=8, help="largest thread count to try")
    args = parser.parse_args()
    deterministic_sum(max(1, args.max_threads))
    cg_poisson(args.plot)
    pagerank_small()


if __name__ == "__main__":
    main()
