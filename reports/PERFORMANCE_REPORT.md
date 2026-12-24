# Atlas performance report (comparison phase)

> **Scope:** these measurements are for Atlas 0.1.0, which used locked deques. For the lock-free deques in 0.2.0, see [CHASE_LEV_DEQUES.md](CHASE_LEV_DEQUES.md).

Status: **measured on one machine, once.** Everything below is read from the stored raw samples in
`benchmarks/results/20261123T204221Z_comparison/` (`results.json` holds every sample; `report.md` and
`comparison.csv` are generated from it by `scripts/benchmark/compare_report.py`). Nothing here was estimated,
extrapolated or copied from another source.

## Setup

| Item | Value |
|---|---|
| CPU / memory / OS | 11th Gen Intel Core i7-11800H (8 cores / 16 threads, laptop), 15.7 GiB, Windows 11 |
| Compiler / flags | GCC 14.2.0 (MSYS2 UCRT64), `-O3 -DNDEBUG`, `-march=native`, hardening on |
| Atlas | 0.1.0, built from commit `31b2d8a` (the run recorded `git_dirty = true` because documentation files were being edited; no library source differed) |
| OpenMP | libgomp bundled with GCC (spec 201511) |
| oneTBB | 2023.2.0, built from the pinned source with this compiler |
| Eigen | 3.4.1 (header-only; AVX512/AVX2 vectorization enabled; OpenMP threading on) |
| BLAS | OpenBLAS 0.3.30 (ILP64, DYNAMIC_ARCH, SkylakeX kernel), the build shipped inside NumPy's Windows wheel, loaded at run time |
| Protocol | sizes = medium, threads {1, 2, 4, 8, 16}, 3 warm-up + 15 measured repetitions, all samples stored |
| Result | 184 instances measured, **0 failed verification** |

Controls **not** applied: no CPU pinning, no frequency/turbo control; the machine was otherwise left idle but
background services were not stopped. The CPU has 8 physical cores, so `threads = 16` uses hyper-threads and
oversubscription effects are expected for every library. Per-cell coefficients of variation are in `report.md`;
4 of 184 instances exceeded CV 0.25 (fork_join at 1 thread for Atlas and TBB, Eigen GEMM at 2 and 16 threads).

The comparison contract (inputs, meaning of `threads = p`, what is timed) is in `docs/performance/comparisons.md`.

## Method of comparing

For each workload and thread count the ratio `median(other) / median(Atlas)` has a 95% bootstrap CI. "Atlas
faster/slower" means the CI excludes 1; otherwise "indistinguishable". The ratio is always given, so a small
significant difference is visible as small. Each external variant is paired with **one** designated Atlas variant
(declared in `compare_report.py` before the run). One reporting defect was found after the first look at the data:
the pairing table did not take effect for the irregular-loop workload and paired some variants with the wrong Atlas
schedule. That was a script bug, fixed (pairing by schedule and distribution) before any text below was written, and
the earlier output was discarded. No pairing was chosen by looking at which result was favourable.

## What was measured

Scope: single machine, GCC on Windows (MinGW libgomp), medium sizes. Ratio > 1 means Atlas took less time.
"All" means all five thread counts (1, 2, 4, 8, 16).

| Workload | Against | Result |
|---|---|---|
| **GEMM** (dense, double) | OpenBLAS | Atlas slower at all (ratio 0.18–0.31: BLAS 3–6× faster) |
| | Eigen | Atlas slower at 1–8 threads (0.22–0.30); Atlas faster at 16 (2.05), where Eigen's time rose with high variance (CV 0.38) |
| | OpenMP loop nest | indistinguishable at 1–4 (0.93–1.06); Atlas slower at 8, 16 (0.81–0.91) |
| | naive sequential | Atlas faster, 4.5× at 1 thread to 30× at 16 |
| **SpMV** | Eigen | Atlas slower at 1, 2, 4, 16 (0.32–0.74); indistinguishable at 8 |
| | OpenMP loop | Atlas faster at 1 and 8 (1.35–1.44), slower at 2 (0.88), indistinguishable at 4, 16 |
| | oneTBB | Atlas slower at 2, 4, 16 (0.54–0.81); indistinguishable at 1, 8 |
| | sequential | indistinguishable at 1–2; Atlas faster at 4–16 (2.0–2.7) |
| **CG** (Poisson) | Eigen | Atlas slower at 1–2 (0.61–0.84), faster at 4–16 (1.27–1.45) |
| **AXPY** | OpenMP | Atlas faster at all (1.14–1.52) |
| | sequential | Atlas faster at all (1.08–1.81) |
| | Eigen | indistinguishable at 1; Atlas faster at 2–16 (1.44–1.72) |
| | oneTBB | Atlas faster at 2, 4 (1.22–1.27); indistinguishable at 1, 8; Atlas slower at 16 (0.93) |
| **Reduce (sum)** | OpenMP | Atlas faster at all (1.34–2.14) |
| | oneTBB | Atlas faster at 2, 4, 8 (1.24–1.25); indistinguishable at 1; slower at 16 (0.85) |
| | Eigen | Atlas slower at 1–2 (0.32–0.67), faster at 4–16 (1.39–2.59) |
| **Irregular loop** (heavy-tailed costs only) | OpenMP loops, same schedule | Atlas faster or indistinguishable (ratios 0.97–1.27) |
| | oneTBB `parallel_for`, simple partitioner (grain 64) | Atlas slower at all (0.72–0.81) |
| | oneTBB `parallel_for`, auto partitioner | Atlas slower at 2–16 (0.69–0.82); indistinguishable at 1 |
| | oneTBB static partitioner | Atlas faster at 2, 8 (1.19–1.77); indistinguishable at 4, 16; slower at 1 (0.95) |
| **Fork–join overhead** (many tiny parallel regions) | OpenMP (libgomp, MinGW) | Atlas faster, 3.9–11.9× at all |
| | oneTBB | **Atlas slower** at all (0.20–0.57: TBB 1.7–5× faster) |
| **Task spawn overhead** | OpenMP tasks | Atlas slower at 1, 2 (0.09–0.50), faster at 4–16 (1.97–4.94) |
| | oneTBB `task_group` | **Atlas slower** at all (0.16–0.33) |

### Reading the table honestly

- **Dense and sparse kernels.** Atlas's GEMM is a portable cache-blocked kernel, 3–6× slower than OpenBLAS and Eigen on this CPU at 8 threads or fewer. Atlas should not be presented as a BLAS replacement. SpMV and CG against the external libraries show no uniform winner: ratios 0.3–1.4 depending on thread count and library.
- **Runtime overheads.** oneTBB's scheduler is faster than Atlas's for fork–join and task spawning here (roughly 2–6×) and for the irregular `parallel_for` with its dynamic partitioners (1.2–1.5×). Atlas's task-spawn and fork–join times *grow* with thread count (task spawn: 58 ms at 1 thread, 154 ms at 16), which points to contention on submission or wake-up paths. This is the most actionable finding and is recorded in `project/TASKS.md`; the cause has **not** been diagnosed.
- **Where Atlas does well.** Against hand-written OpenMP loops for loop-shaped workloads (AXPY, reduction, irregular loops), against libgomp's fork–join on MinGW, and OpenMP tasks at ≥ 4 threads. The OpenMP numbers are specific to MinGW's libgomp and say nothing about OpenMP on Linux or MSVC.
- No result here supports a general claim that Atlas is faster than oneTBB, OpenMP or Eigen. Only the specific, machine-bound statements in the table are supported.

## Not compared

Graph algorithms (no external graph library), task graphs (no equivalent oneTBB workload implemented), memory
allocators, GMRES/Jacobi vs Eigen (different algorithms), other CPUs/OSes/compilers, other problem sizes, irregular
sparse matrices (SpMV uses one generated matrix family), irregular loops with uniform or linear costs (the comparison
workload uses heavy-tailed costs only; E1/E2 cover the other distributions for Atlas alone), power, hardware counters.
Compile-time was not measured in this run (`compile_seconds` is `null` in `environment.json`; `run_comparison.py --rebuild` records it).

## Reproduce

```sh
cmake -S . -B build/compare -G Ninja -DCMAKE_BUILD_TYPE=Release -DATLAS_BUILD_COMPARE=ON \
      -DATLAS_BUILD_TESTS=OFF -DATLAS_BUILD_EXAMPLES=OFF -DATLAS_COMPARE_FETCH_DEPS=ON -DATLAS_MARCH_NATIVE=ON
cmake --build build/compare --target atlas-compare
python scripts/benchmark/run_comparison.py --build-dir build/compare --blas-lib <path to an OpenBLAS/CBLAS shared library>
```

`ATLAS_COMPARE_FETCH_DEPS=ON` downloads pinned Eigen and oneTBB sources (network access at configure time); with it OFF, installed packages are used.

## Release benchmark (Atlas only, commit 2413b56)

`benchmarks/results/20261126T203922Z_release-v0.1.0-rc/`: 210 instances, 0 verification failures, 0 with CV > 0.25; Release build without `-march=native`; 3 warm-up + 15 repetitions. Headline figures are in `docs/release_notes/v0.1.0.md` and the full tables in that directory's `report.md`.

Compared with the Nov 23 default-suite run (`scripts/benchmark/compare.py`): 173 instances faster, 36 unchanged, 1 slower (fork_join at 4 threads, +14.9%). **This is not evidence of a code speed-up**: the sequential baselines, whose code did not change, also got 10–55% faster, so the difference is mostly machine state (power/thermal/background) on different days. It shows how large day-to-day variation is on this laptop.

An earlier attempt the same day recorded a stale commit id and is kept under `superseded/` with an explanation.

## Earlier Atlas-only results

`reports/PERFORMANCE_AUDIT.md` and `benchmarks/results/*_default-suite/` hold the Atlas-versus-own-sequential-baseline suite from the
build phase. Those numbers predate the audit fixes; the release benchmark above supersedes them.

## Threats to validity

Single run on a laptop CPU with turbo; no pinning; MinGW-specific OpenMP behaviour; one BLAS build; verification
tolerances are each benchmark's own; Atlas, Eigen and the loop code share `-march=native` while OpenBLAS selects its own
kernel; not repeated on another day. The CIs capture only within-run sampling noise, so treat ratios within about ±15% of 1
as unreliable even where the CI excludes 1.
