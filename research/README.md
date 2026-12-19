# Atlas Research

**Theme:** adaptive scheduling and memory behaviour in irregular computational workloads.

This directory holds everything needed to state, run, reproduce and report experiments built on Atlas and AtlasBench. Findings are written up only from stored measurements, and every report states its limitations.

## Layout

| Path | Contents |
|---|---|
| `research_questions/` | numbered research questions (RQ1…) with motivation, variables and planned experiments |
| `research_questions/hypothesis_template.md` | template for pre-registering a hypothesis before running |
| `experiment_configs/` | AtlasBench configs, one per experiment (`*.cfg`) |
| `experiment_scripts/` | `run_experiment.py` (runs a config), analysis scripts (`analyze_*.py`) |
| `datasets/` | dataset policy; Atlas currently uses generated inputs only |
| `results/` | raw results per run: `<UTC timestamp>_<label>/` with config, command, JSON/CSV, report, analysis |
| `results/superseded/` | runs invalidated by a methodology change, kept for transparency |
| `reproducibility/` | the Atlas Reproducibility Benchmark (`atlas-repro`): method, results, raw bit patterns |
| `reports/` | experiment reports, plus templates for reports and technical papers |

## Reproducing an experiment

```sh
cmake --preset release && cmake --build --preset release
python research/experiment_scripts/run_experiment.py research/experiment_configs/scheduling_study.cfg
python research/experiment_scripts/analyze_scheduling.py research/results/<run>/results.json
```

Record your machine (the results JSON does this automatically), close other workloads, and where possible disable turbo/boost or fix the CPU frequency. Report the CV of each measurement.

## Status

| Item | Status |
|---|---|
| RQ1 (loop schedules under irregularity) | pilot experiment E1 run on one laptop (third run, after two methodology/runtime corrections); see `reports/E1_pilot_report.md` |
| RQ2 (work stealing vs central queue) | covered by E1 data (scheduler dimension); pilot only |
| RQ3 (task granularity) | partial (grain = auto vs 64 in E1); dedicated sweep planned |
| RQ4 (memory locality interaction) | planned; requires memory-bound irregular workloads (SpMV on power-law matrices) |

No conclusions beyond the pilot observations have been drawn.
