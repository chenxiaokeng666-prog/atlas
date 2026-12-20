import numpy as np
import pytest

import atlas_hpc as ah


def wide(n, seed):
    rng = np.random.default_rng(seed)
    return (rng.random(n) - 0.5) * 10.0 ** rng.uniform(-8, 8, n)


def test_sum_dot_norm_match_numpy():
    x, y = wide(100_000, 1), wide(100_000, 2)
    assert ah.sum(x) == pytest.approx(np.sum(x), rel=1e-10, abs=1e-6)
    assert ah.dot(x, y) == pytest.approx(np.dot(x, y), rel=1e-10, abs=1e-6)
    assert ah.norm2(x) == pytest.approx(np.linalg.norm(x), rel=1e-12)


@pytest.mark.parametrize("fn", ["sum", "dot"])
def test_bitwise_identical_across_thread_counts(fn):
    x, y = wide(500_000, 3), wide(500_000, 4)
    results = set()
    for t in (1, 2, 3, 4, 8):
        ah.set_num_threads(t)
        assert ah.get_num_threads() == t
        for _ in range(3):
            v = ah.sum(x) if fn == "sum" else ah.dot(x, y)
            results.add(np.float64(v).tobytes())
    ah.set_num_threads(0)
    assert len(results) == 1


def test_cg_solves_poisson_and_is_reproducible():
    A = ah.poisson_2d(40, 40)
    b = np.ones(A.shape[0])
    sols = set()
    for t in (1, 2, 4):
        ah.set_num_threads(t)
        r = ah.cg(A, b, rtol=1e-10)
        assert r.converged and r.relative_residual < 1e-9
        sols.add(r.x.tobytes())
    ah.set_num_threads(0)
    assert len(sols) == 1
    assert np.linalg.norm(A @ r.x - b) / np.linalg.norm(b) < 1e-9


def test_gmres_and_jacobi():
    import scipy.sparse as sp
    n = 200
    A = sp.diags([-1.0, 4.0, -1.5], [-1, 0, 1], shape=(n, n), format="csr")  # nonsymmetric
    b = np.arange(1.0, n + 1)
    r = ah.gmres(A, b, rtol=1e-10, restart=20, preconditioner="jacobi")
    assert r.converged
    assert np.allclose(A @ r.x, b, rtol=1e-8)


def test_dense_input_and_x0():
    A = np.array([[4.0, 1.0], [1.0, 3.0]])
    r = ah.cg(A, np.array([1.0, 2.0]), x0=np.zeros(2))
    assert np.allclose(r.x, np.linalg.solve(A, [1.0, 2.0]))


def test_graph_algorithms():
    edges = np.array([[0, 1], [1, 2], [2, 3], [4, 5]])
    d = ah.bfs(6, edges, 0, directed=False)
    assert d.tolist() == [0, 1, 2, 3, -1, -1]
    labels = ah.connected_components(6, edges)
    assert labels[0] == labels[3] and labels[4] == labels[5] and labels[0] != labels[4]
    pr = ah.pagerank(6, edges)
    assert pr.shape == (6,) and abs(pr.sum() - 1.0) < 1e-9


def test_errors():
    with pytest.raises(ValueError):
        ah.dot(np.ones(3), np.ones(4))
    with pytest.raises(ValueError):
        ah.bfs(3, np.array([[0, 7]]), 0)
    with pytest.raises(ValueError):
        ah.cg(ah.poisson_2d(4, 4), np.ones(16), preconditioner="ilu")
