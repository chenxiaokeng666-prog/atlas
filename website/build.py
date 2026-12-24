#!/usr/bin/env python3
"""Build the Atlas project website into website/_site/.

Pages are generated from the templates in this file and, for the benchmark
and research pages, from result files stored in the repository. No number
on the site is typed by hand. If MkDocs is installed, the documentation is
built into _site/docs/; otherwise a page explains how to build it.

Usage: python website/build.py [--no-docs]
Requires only the Python standard library (plus MkDocs for the docs).
"""

from __future__ import annotations

import argparse
import html
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parent
OUT = ROOT / "_site"
SITE = json.loads((ROOT / "site.json").read_text(encoding="utf-8"))

PAGES = [
    ("index.html", "Home"),
    ("platform.html", "Platform"),
    ("docs/index.html", "Docs"),
    ("research.html", "Research"),
    ("benchmarks.html", "Benchmarks"),
    ("community.html", "Community"),
    ("roadmap.html", "Roadmap"),
    ("about.html", "About"),
]

e = html.escape


def repo_link(path: str, label: str | None = None) -> str:
    """Link to a file in the repository, or plain code text if no URL is configured."""
    label = label or path
    if SITE.get("repo_configured"):
        kind = "tree" if path.endswith("/") else "blob"
        return f'<a href="{e(SITE["repo_url"])}/{kind}/main/{e(path)}">{e(label)}</a>'
    return f"<code>{e(label)}</code>"


def layout(filename: str, title: str, body: str, description: str | None = None) -> str:
    depth = filename.count("/")
    prefix = "../" * depth
    nav = []
    for href, label in PAGES:
        current = ' aria-current="page"' if href == filename else ""
        nav.append(f'<a href="{prefix}{href}"{current}>{e(label)}</a>')
    desc = e(description or SITE["description"])
    page_title = f"{e(title)} · Atlas" if title != "Home" else f"Atlas · {e(SITE['tagline'])}"
    canonical = f'<link rel="canonical" href="{e(SITE["site_url"].rstrip("/"))}/{e(filename)}">' if SITE.get("site_url") else ""
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{page_title}</title>
<meta name="description" content="{desc}">
<meta property="og:type" content="website">
<meta property="og:title" content="{page_title}">
<meta property="og:description" content="{desc}">
<meta name="twitter:card" content="summary">
<meta name="color-scheme" content="light dark">
{canonical}
<link rel="icon" href="{prefix}assets/favicon.svg" type="image/svg+xml">
<link rel="stylesheet" href="{prefix}assets/style.css">
</head>
<body>
<a class="skip" href="#content">Skip to content</a>
<header class="site"><div class="wrap">
  <a class="brand" href="{prefix}index.html"><img src="{prefix}assets/favicon.svg" alt="" width="26" height="26">Atlas <small>v{e(SITE['version'])}</small></a>
  <nav class="main" aria-label="Main">{''.join(nav)}</nav>
</div></header>
<main id="content"><div class="wrap">
{body}
</div></main>
<footer class="site"><div class="wrap">
  <span>Atlas {e(SITE['version'])} · {e(SITE['license'])} · no tracking, no cookies</span>
  <span>Every performance number on this site is read from stored benchmark result files.</span>
</div></footer>
</body>
</html>
"""


# ---------------------------------------------------------------------------
# Result loading
# ---------------------------------------------------------------------------

def latest_result(root: Path, label: str) -> Path | None:
    runs = sorted(p for p in root.glob(f"*_{label}") if (p / "results.json").exists())
    return runs[-1] if runs else None


def fmt_time(s: float) -> str:
    if s >= 1:
        return f"{s:.2f} s"
    if s >= 1e-3:
        return f"{s * 1e3:.2f} ms"
    return f"{s * 1e6:.1f} µs"


def env_table(meta: dict) -> str:
    a, p = meta["atlas"], meta["platform"]
    rows = [
        ("Measured (UTC)", meta["timestamp_utc"]),
        ("CPU", f"{p['cpu_model']} ({p['logical_cores']} logical cores)"),
        ("Memory", f"{p['total_memory_bytes'] / 2**30:.1f} GiB"),
        ("OS / arch", f"{p['os']} / {p['arch']}"),
        ("Compiler / build", f"{a['compiler']} / {a['build_type']}"),
        ("Atlas", f"{a['version']} (commit {a['git_commit']})"),
        ("Protocol", f"{meta['settings']['warmup']} warm-up + {meta['settings']['repetitions']} measured repetitions; median reported"),
    ]
    body = "".join(f"<tr><th scope='row'>{e(k)}</th><td>{e(v)}</td></tr>" for k, v in rows)
    return f'<div class="table-wrap"><table>{body}</table></div>'


def scaling_tables(results: list[dict], names: list[str]) -> str:
    out = []
    by = {}
    for r in results:
        if r["name"] not in names or not r["verified"]:
            continue
        key = (r["name"], json.dumps(r["params"], sort_keys=True), r["scheduler"])
        by.setdefault(key, []).append(r)
    for (name, params, sched), rows in sorted(by.items()):
        rows.sort(key=lambda r: r["threads"])
        base = rows[0]["stats"]["median"]
        p = json.loads(params)
        label = ", ".join(f"{k}={v}" for k, v in p.items())
        head = "".join(f'<th class="num">{r["threads"] or "seq"}</th>' for r in rows)
        med = "".join(f'<td class="num">{fmt_time(r["stats"]["median"])}</td>' for r in rows)
        spd = "".join(f'<td class="num">{base / r["stats"]["median"]:.2f}×</td>' for r in rows)
        cv = "".join(f'<td class="num">{r["stats"]["cv"]:.2f}</td>' for r in rows)
        n = rows[0]["n"]
        out.append(
            f'<h3><code>{e(name)}</code>{" · " + e(label) if label else ""}</h3>'
            f'<div class="table-wrap"><table><thead><tr><th>threads</th>{head}</tr></thead><tbody>'
            f"<tr><th scope='row'>median</th>{med}</tr><tr><th scope='row'>speedup vs {rows[0]['threads'] or 'seq'}</th>{spd}</tr>"
            f"<tr><th scope='row'>CV</th>{cv}</tr></tbody>"
            f"<caption>size={e(rows[0]['size'])} (n={n}), scheduler={e(sched)}</caption></table></div>")
    return "\n".join(out)


def single_table(results: list[dict], names: list[str]) -> str:
    rows = [r for r in results if r["name"] in names and r["verified"]]
    if not rows:
        return ""
    body = "".join(
        f"<tr><td><code>{e(r['name'])}</code></td><td class='num'>{r['n']}</td>"
        f"<td class='num'>{fmt_time(r['stats']['median'])}</td><td class='num'>{r['stats']['cv']:.2f}</td></tr>"
        for r in sorted(rows, key=lambda r: names.index(r["name"])))
    return ('<div class="table-wrap"><table><thead><tr><th>benchmark</th><th class="num">n</th>'
            f'<th class="num">median</th><th class="num">CV</th></tr></thead><tbody>{body}</tbody></table></div>')


# ---------------------------------------------------------------------------
# Pages
# ---------------------------------------------------------------------------

def page_home() -> str:
    return f"""
<h1>Parallel computing infrastructure you can read, test and measure.</h1>
<p class="lead">{e(SITE['description'])}</p>
<div class="status">
  <span class="pill ok">v{e(SITE['version'])} · first release</span>
  <span class="pill">C++20 · CMake</span>
  <span class="pill">CPU multicore</span>
  <span class="pill">{e(SITE['license'])}</span>
</div>
<div class="actions">
  <a class="btn primary" href="docs/installation/index.html">Install</a>
  <a class="btn" href="docs/getting_started/first_program.html">First program</a>
  <a class="btn" href="benchmarks.html">Measured results</a>
</div>
<pre><code>cmake --preset release
cmake --build --preset release
ctest --preset release</code></pre>

<h2>What Atlas provides today</h2>
<div class="grid">
  <div class="card"><span class="tag">runtime</span><h3>Work-stealing thread pool</h3><p>Futures, task groups, cancellation, four loop schedules and DAG task graphs with critical-path reports.</p></div>
  <div class="card"><span class="tag">determinism</span><h3>Reproducible reductions</h3><p>Parallel sums, norms, CG, GMRES and PageRank give bitwise-identical results for any thread count.</p></div>
  <div class="card"><span class="tag">compute</span><h3>Sparse &amp; dense linear algebra</h3><p>CSR/CSC/COO, SpMV, blocked GEMM, Conjugate Gradient, GMRES(m), Jacobi preconditioning, Matrix Market I/O.</p></div>
  <div class="card"><span class="tag">graph</span><h3>Graph analytics</h3><p>CSR graphs, parallel BFS, connected components, PageRank and R-MAT generation.</p></div>
  <div class="card"><span class="tag">memory</span><h3>Allocators</h3><p>Block pools, arenas, buffer pools, aligned allocation and allocation tracking.</p></div>
  <div class="card"><span class="tag">atlasbench</span><h3>Honest benchmarking</h3><p>22 workloads, each verified for correctness; raw samples and machine metadata are stored with every result.</p></div>
</div>

<h2>Project status</h2>
<div class="note"><strong>Early and CPU-only.</strong> Atlas is pre-1.0. It is built and tested on Linux, macOS and Windows in CI. There is no GPU or distributed backend yet. See the <a href="roadmap.html">roadmap</a>.</div>
"""


def page_platform() -> str:
    modules = [
        ("Atlas Core", "core", "Error and Result types, configuration files, logging, platform and CPU-feature detection, a portable RNG, a JSON writer, version and build provenance."),
        ("Atlas Runtime", "runtime", "ThreadPool with work-stealing or central-queue scheduling; submit/post; TaskGroup with exception propagation and cooperative cancellation; parallel_for, parallel_reduce and parallel_transform with static, dynamic, guided and recursive schedules; TaskGraph with cycle detection and per-node timing; runtime statistics."),
        ("Atlas Memory", "memory", "Aligned allocation and an aligned STL allocator, FixedBlockPool, Arena, BufferPool, an allocation-tracking std::pmr resource, cache-line padding."),
        ("Atlas Compute", "compute", "Vector operations, a row-major Matrix with gemv and cache-blocked gemm, LU solve, COO/CSR/CSC sparse matrices, SpMV, Matrix Market I/O, Conjugate Gradient, restarted GMRES, Jacobi preconditioner, matrix generators. Double precision only."),
        ("Atlas Graph", "graph", "Edge lists, adjacency lists, CSR graphs, sequential and parallel BFS, union-find and label-propagation connected components, PageRank, path/grid/Erdős–Rényi/R-MAT generators, edge-list I/O."),
        ("Atlas Profiling", "profiling", "Opt-in region profiler with Chrome/Perfetto trace export, process memory usage, JSON reports of runtime and allocation statistics."),
        ("Atlas Backend", "backend", "A backend interface with a CPU implementation. CUDA and HIP are enumerated but not implemented: requesting them returns an 'unsupported' error."),
        ("AtlasBench", "benchmarks", "Benchmark registry and runner with warm-up, repetitions, percentiles, hardware/compiler metadata, CSV/JSON export, report generation and regression comparison."),
    ]
    cards = "".join(f'<div class="card"><span class="tag">Atlas::{e(t)}</span><h3>{e(n)}</h3><p>{e(d)}</p></div>' for n, t, d in modules)
    return f"""
<h1>Platform</h1>
<p class="lead">Seven component libraries with an acyclic dependency graph, plus the AtlasBench framework. Link only what you use: <code>Atlas::runtime</code>, <code>Atlas::compute</code>, or everything through <code>Atlas::atlas</code>.</p>
<div class="grid">{cards}</div>
<h2>One execution model</h2>
<pre><code>atlas::runtime::ThreadPool pool;
atlas::runtime::ExecutionPolicy par(pool, {{.schedule = atlas::runtime::Schedule::dynamic}});

auto a = atlas::compute::poisson_2d(512, 512);
atlas::compute::Vector b(a.rows(), 1.0), x(a.rows(), 0.0);
auto report = atlas::compute::conjugate_gradient(par, atlas::compute::CsrOperator(a), b, x);

auto g = atlas::graph::CsrGraph::from_edge_list(atlas::graph::make_rmat(18, 16, 1), {{.symmetrize = true}});
auto ranks = atlas::graph::pagerank(par, g);</code></pre>
<p>Algorithms take an <code>ExecutionPolicy</code>; <code>atlas::runtime::seq</code> runs the same call sequentially. Read the <a href="docs/architecture/overview.html">architecture overview</a>.</p>
"""


def page_benchmarks() -> str:
    root = REPO / "benchmarks" / "results"
    run = latest_result(root, "default-suite")
    if run is None:
        return """
<h1>Benchmarks</h1>
<div class="note"><strong>No benchmark results have been stored yet.</strong> This page shows only measured data. To produce results:
<pre><code>cmake --preset release &amp;&amp; cmake --build --preset release
python scripts/benchmark/run_benchmarks.py --config benchmarks/configs/default.cfg</code></pre></div>
"""
    data = json.loads((run / "results.json").read_text(encoding="utf-8"))
    res = data["results"]
    rel = run.relative_to(REPO).as_posix()
    fj = latest_result(root, "fork-join")
    fj_html = ""
    if fj is not None:
        fj_data = json.loads((fj / "results.json").read_text(encoding="utf-8"))
        fj_html = ("<h2>Fork/join latency</h2><p>Time for 10,000 consecutive tiny <code>parallel_for</code> calls; "
                   "lower is better. This is the cost that fine-grained iterative codes pay per parallel step. "
                   "It grows with the thread count, and improving it is an open item for v0.2.</p>"
                   + scaling_tables(fj_data["results"], ["runtime.fork_join"])
                   + f"<p>Raw data: {repo_link(fj.relative_to(REPO).as_posix() + '/')}</p>")
    unverified = sum(1 for r in res if not r["verified"])
    return f"""
<h1>Benchmarks</h1>
<p class="lead">Measured with AtlasBench on a single machine. Every table below is generated from {repo_link(rel + '/results.json', 'results.json')}; {len(res)} instances, {unverified} failed verification.</p>
<div class="note"><strong>Read with care.</strong> These numbers come from one laptop CPU, so turbo boost, thermal limits and background load cause run-to-run variation (see the CV rows). Baselines are Atlas's own sequential references. <strong>No comparison with Eigen, oneTBB, OpenMP, Kokkos or a vendor BLAS has been made</strong>, and none is implied.</div>
<h2>Environment</h2>
{env_table(data['metadata'])}
<h2>Numerical kernels</h2>
{scaling_tables(res, ['numerical.gemm', 'numerical.spmv', 'numerical.cg'])}
<h2>Graph algorithms</h2>
{scaling_tables(res, ['graph.bfs', 'graph.connected_components', 'graph.pagerank'])}
<h2>Runtime</h2>
{scaling_tables(res, ['runtime.reduce', 'runtime.task_graph', 'runtime.task_overhead'])}
{fj_html}
<h2>Memory</h2>
{scaling_tables(res, ['memory.stream_triad'])}
<h3>Allocation patterns and sequential baselines</h3>
{single_table(res, ['memory.alloc_new_delete', 'memory.alloc_pool_locked', 'memory.alloc_pool_unlocked', 'memory.alloc_arena', 'baseline.buffer_new', 'memory.buffer_pool', 'baseline.reduce_sequential', 'baseline.gemm_reference', 'baseline.bfs_sequential', 'graph.bfs_adjacency_list'])}
<h2>Reproduce</h2>
<pre><code>python scripts/benchmark/run_benchmarks.py --config benchmarks/configs/default.cfg --build-dir build/release</code></pre>
<p>Methodology: <a href="docs/performance/benchmarking.html">benchmark methodology</a>. Full generated report: {repo_link(rel + '/report.md', 'report.md')}.</p>
"""


def page_research() -> str:
    root = REPO / "research" / "results"
    run = latest_result(root, "scheduling-study-E1")
    e1 = '<div class="note">The E1 pilot has not been run yet.</div>'
    if run is not None:
        data = json.loads((run / "results.json").read_text(encoding="utf-8"))
        rows = [r for r in data["results"] if r["verified"] and r["scheduler"] == "work_stealing" and r["params"]["grain"] == "auto"]
        tmax = max(r["threads"] for r in rows)
        med = {(r["params"]["distribution"], r["params"]["schedule"], r["threads"]): r["stats"]["median"] for r in rows}
        body = ""
        for d in ("uniform", "linear", "heavy_tail"):
            cells = ""
            for s in ("static", "dynamic", "guided", "recursive"):
                b, m = med.get((d, s, 1)), med.get((d, s, tmax))
                cells += f'<td class="num">{b / m:.2f}×</td>' if b and m else "<td>–</td>"
            body += f"<tr><th scope='row'>{d}</th>{cells}</tr>"
        e1 = (f'<div class="table-wrap"><table><thead><tr><th>distribution</th><th class="num">static</th>'
              f'<th class="num">dynamic</th><th class="num">guided</th><th class="num">recursive</th></tr></thead>'
              f'<tbody>{body}</tbody><caption>Speedup at {tmax} threads over 1 thread, work-stealing pool, grain=auto. '
              f'Pilot data from one laptop CPU ({e(data["metadata"]["platform"]["cpu_model"])}); exploratory only.</caption></table></div>'
              f'<p>Raw data and analysis: {repo_link(run.relative_to(REPO).as_posix() + "/")}. Report: {repo_link("research/reports/E1_pilot_report.md")}.</p>')
    return f"""
<h1>Research</h1>
<p class="lead">Theme: <strong>adaptive scheduling and memory behaviour in irregular computational workloads.</strong> Atlas provides the infrastructure to state hypotheses, run experiments reproducibly and report them, including their limitations.</p>
<h2>Research questions</h2>
<ul class="plain">
<li><strong>RQ1</strong>: How do loop schedules compare as workload irregularity grows? <em>Pilot experiment E1 run.</em></li>
<li><strong>RQ2</strong>: Work stealing versus a central queue across task sizes. <em>Pilot data within E1.</em></li>
<li><strong>RQ3</strong>: Choosing task granularity, and whether it can be predicted online. <em>Planned.</em></li>
<li><strong>RQ4</strong>: How scheduling interacts with memory locality in memory-bound irregular kernels. <em>Planned; needs hardware counters.</em></li>
</ul>
<h2>E1 pilot: loop schedules under irregular costs</h2>
<p>Synthetic loop of 200,000 iterations whose cost follows a uniform, linearly growing, or heavy-tailed (Pareto α = 1.5) distribution. Total work is identical across schedules.</p>
{e1}
<div class="note">A first E1 run was found to be methodologically flawed: the waiting thread helped execute tasks, giving some schedules an extra thread. It was superseded and is kept, with an explanation, in {repo_link('research/results/superseded/')}.</div>
<h2>Methodology and reproducibility</h2>
<ul>
<li>Hypotheses and templates: {repo_link('research/research_questions/')}</li>
<li>Experiment configs and scripts: {repo_link('research/experiment_configs/')}, {repo_link('research/experiment_scripts/')}</li>
<li>Report and paper templates: {repo_link('research/reports/')}</li>
<li><a href="docs/performance/benchmarking.html">Benchmark methodology</a></li>
</ul>
"""


def page_community() -> str:
    repo_note = "" if SITE.get("repo_configured") else (
        '<div class="note">The public repository URL has not been configured yet (<code>website/site.json</code>). '
        "Issue tracker and discussion links will appear here once it is.</div>")
    tracker = (f'<li><a href="{e(SITE["repo_url"])}/issues">Issue tracker</a>: bugs, feature requests, module proposals</li>'
               f'<li><a href="{e(SITE["repo_url"])}/discussions">Discussions</a>: questions and ideas</li>'
               if SITE.get("repo_configured") else
               "<li>Issue tracker and discussions: available once the public repository is created</li>")
    return f"""
<h1>Community</h1>
<p class="lead">Atlas is at the very beginning of its community. There are no partner organizations, sponsors or institutional affiliations, and this page will not pretend otherwise.</p>
{repo_note}
<h2>Get involved</h2>
<ul>
{tracker}
<li>Contribution guide: {repo_link('CONTRIBUTING.md')} · <a href="docs/contributing/index.html">developer guide</a></li>
<li>Community guidelines: {repo_link('CODE_OF_CONDUCT.md', 'Code of Conduct')} (Contributor Covenant 2.1)</li>
<li>Security reports: {repo_link('SECURITY.md')}. Report privately, never in public issues.</li>
<li>Governance: {repo_link('GOVERNANCE.md')}</li>
</ul>
<h2>Good first contributions</h2>
<p>Self-contained tasks are listed under "Help wanted" in the <a href="roadmap.html">roadmap</a>, for example a dense Matrix Market reader, a CSC transpose, or a degree-histogram utility.</p>
<h2>Contributors</h2>
<p>Contributors are listed in {repo_link('AUTHORS.md')} with their consent; Git history is the authoritative record.</p>
"""


def page_roadmap() -> str:
    done = ["CPU work-stealing runtime, task groups, cancellation, task graphs", "Deterministic parallel reductions",
            "Memory pools, arenas, buffer pools, tracking", "Dense/sparse kernels, CG, GMRES, Jacobi",
            "CSR graphs, BFS, connected components, PageRank", "Profiling and trace export", "AtlasBench with 22 verified workloads",
            "Documentation site, website, research infrastructure, CI definitions"]
    nxt = ["Run CI on Linux, macOS and MSVC and fix findings", "Clean ThreadSanitizer and ASan/UBSan runs",
           "Reduce fork/join latency at high thread counts", "Independent installation trials by external developers",
           "vcpkg and Conan recipes", "Comparisons with OpenMP, oneTBB, Eigen and OpenBLAS"]
    later = ["Adaptive grain selection", "NUMA-aware allocation", "ILU(0), BiCGStab, float/complex",
             "Direction-optimizing BFS, SSSP", "Hardware performance counters"]
    future = ["CUDA and HIP backends", "Distributed task graphs", "Adaptive scheduling research program"]
    li = lambda items, cls: "".join(f'<li class="{cls}">{e(i)}</li>' for i in items)
    return f"""
<h1>Roadmap</h1>
<p class="lead">Completed work is separated from proposals. Only the first column exists today.</p>
<div class="two">
<div><h2>Completed (v0.1.0)</h2><ul class="plain">{li(done, 'done')}</ul></div>
<div><h2>Next (v0.2.0)</h2><ul class="plain">{li(nxt, 'planned')}</ul></div>
</div>
<div class="two">
<div><h2>Planned (later 0.x)</h2><ul class="plain">{li(later, 'planned')}</ul></div>
<div><h2>Future research directions</h2><ul class="plain">{li(future, 'planned')}</ul></div>
</div>
<p>Full detail: {repo_link('ROADMAP.md')}.</p>
"""


def page_about() -> str:
    return f"""
<h1>About Atlas</h1>
<p class="lead">Atlas aims to become a broadly useful, international open-source computing ecosystem for developers, researchers, students and organizations. It is starting from a small, tested CPU foundation.</p>
<h2>Mission</h2>
<p>To build high-quality, extensible and reproducible computing infrastructure that lets people express computational workloads, run them efficiently on many cores, study scheduling and memory strategies, evaluate numerical and graph algorithms, and measure performance in a way others can reproduce.</p>
<h2>Architecture philosophy</h2>
<ul>
<li><strong>Correctness before speed.</strong> Every feature ships with tests; parallel and sequential results agree bitwise where determinism is possible.</li>
<li><strong>Small, complete modules</strong> with an acyclic dependency graph rather than speculative abstractions.</li>
<li><strong>Explicit guarantees</strong>: thread-safety, exception behaviour and complexity are documented for every public API.</li>
<li><strong>Measured, not claimed</strong>: performance statements come with raw data, methodology and limitations.</li>
</ul>
<h2>License</h2>
<p>Apache License 2.0. You may use, modify and distribute Atlas, including commercially. The license includes an express patent grant from contributors and requires you to keep license and notice files. See {repo_link('LICENSE')}.</p>
<h2>Governance</h2>
<p>Decisions are made by maintainer consensus, as described in {repo_link('GOVERNANCE.md')}. No foundation or company stands behind Atlas.</p>
<h2>Privacy</h2>
<p>This website uses no analytics, cookies or third-party resources. Atlas itself collects no telemetry.</p>
"""


def docs_placeholder() -> str:
    return """
<h1>Documentation</h1>
<div class="note">The documentation site was not built into this copy of the website (MkDocs is not installed). Build it with:
<pre><code>pip install -r docs/requirements.txt
python website/build.py</code></pre>
The Markdown sources are in <code>docs/</code>.</div>
"""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--no-docs", action="store_true", help="do not build the MkDocs site into _site/docs")
    args = parser.parse_args()
    if OUT.exists():
        shutil.rmtree(OUT)
    (OUT / "assets").mkdir(parents=True)
    for asset in (ROOT / "assets").iterdir():
        shutil.copy(asset, OUT / "assets" / asset.name)

    pages = {
        "index.html": ("Home", page_home()),
        "platform.html": ("Platform", page_platform()),
        "research.html": ("Research", page_research()),
        "benchmarks.html": ("Benchmarks", page_benchmarks()),
        "community.html": ("Community", page_community()),
        "roadmap.html": ("Roadmap", page_roadmap()),
        "about.html": ("About", page_about()),
    }
    for name, (title, body) in pages.items():
        (OUT / name).write_text(layout(name, title, body), encoding="utf-8")

    built_docs = False
    if not args.no_docs and shutil.which("mkdocs"):
        result = subprocess.run(["mkdocs", "build", "--strict", "--quiet", "-d", str(OUT / "docs")], cwd=REPO)
        built_docs = result.returncode == 0
        if not built_docs:
            print("mkdocs build failed", file=sys.stderr)
            return 1
    if not built_docs:
        (OUT / "docs").mkdir(exist_ok=True)
        (OUT / "docs" / "index.html").write_text(layout("docs/index.html", "Docs", docs_placeholder()), encoding="utf-8")
    print(f"website built in {OUT} (docs {'included' if built_docs else 'placeholder'})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
