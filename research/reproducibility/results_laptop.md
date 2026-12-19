| Workload | Library | Method | Verdict | Distinct results | Max relative spread |
|---|---|---|---|---|---|
| sum | serial | left-to-right loop | **REPRODUCIBLE** | 1 | 0.00e+00 |
| sum | Atlas | runtime::parallel_reduce | **REPRODUCIBLE** | 1 | 0.00e+00 |
| sum | OpenMP | parallel for reduction(+) schedule(static) | varies run to run | 10 | 1.81e-13 |
| sum | OpenMP | parallel for reduction(+) schedule(dynamic) | varies run to run | 20 | 2.76e-13 |
| sum | oneTBB | parallel_reduce | varies run to run | 20 | 2.35e-13 |
| sum | oneTBB | parallel_deterministic_reduce | **REPRODUCIBLE** | 1 | 0.00e+00 |
| dot | Atlas | compute::dot | **REPRODUCIBLE** | 1 | 0.00e+00 |
| dot | OpenMP | parallel for reduction(+) schedule(static) | varies run to run | 10 | 1.24e-13 |
| dot | oneTBB | parallel_reduce | varies run to run | 19 | 1.27e-13 |
| cg_poisson_160 | Atlas | textbook CG, dot via parallel_reduce | **REPRODUCIBLE** | 1 | 0.00e+00 |
| cg_poisson_160 | OpenMP | textbook CG, dot via reduction(+) | varies run to run | 16 | 1.63e-13 |
| cg_poisson_160 | oneTBB | textbook CG, dot via parallel_reduce | varies run to run | 21 | 1.56e-13 |

Thread counts: 1, 2, 4, 8, 16; 5 runs each. "Distinct results" counts different bit patterns across all 25 runs.
