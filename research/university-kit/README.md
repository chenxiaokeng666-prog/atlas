# University kit

Material for one or two lab sessions on parallel computing with Atlas. It has not been used in a course yet. If you try it, please [open an issue](https://github.com/lokeshyarlagadda473/atlas/issues) and tell us what went wrong.

**Students need:** a C++20 compiler, CMake 3.21 or later, and basic C++. No GPU or cluster is needed.

| File | Contents | Time |
|---|---|---|
| [lab1_reductions.md](lab1_reductions.md) | Why parallel sums change, and how to fix the order | about 60 min |
| [lab2_task_graphs.md](lab2_task_graphs.md) | Task graphs, critical path and reading a trace | about 60 min |
| [benchmark_report_template.md](benchmark_report_template.md) | A report format that makes results checkable | with either lab |

## Set-up

```sh
git clone https://github.com/lokeshyarlagadda473/atlas
cd atlas
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DATLAS_BUILD_TESTS=OFF
cmake --build build
./build/examples/scientific
```

The last line of output should be `all checks passed`.

## Data and licences

Both labs generate their own data, so there is nothing to download. If you add a public dataset, record its source, version and licence, and check that the licence lets you share it with students. Atlas is under the Apache-2.0 licence. To cite it, use [CITATION.cff](../../CITATION.cff).

Longer course outlines are in [ATLAS_ACADEMY.md](../../ecosystem/ATLAS_ACADEMY.md).
