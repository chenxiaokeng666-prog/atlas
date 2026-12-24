# v0.2.0 release record

This file tracks `docs/contributing/release.md` for v0.2.0. Prepared 2026-12-11.

## Every-release checklist

| # | Step | Status | Evidence |
|---|---|---|---|
| 1 | CI green on all platforms for the release commit | Check on the preparation commit before tagging | GitHub Actions on `main` |
| 2 | `install_test.py` passes | Done (Windows GCC, local) | `Atlas 0.2.0: sum=500500 cg converged=1 iterations=59 bfs(99)=18`; Linux is covered by the CI `install-consumer` job |
| 2a | Long stress run | Done | `stress` workflow green on 5f68b45 (includes the new exactly-once deque test, under TSan and ASan) |
| 2b | Security review re-read; Actions pinned by SHA | Unchanged since v0.1.0; Actions still SHA-pinned | `reports/SECURITY_REVIEW.md` |
| 2c | Secrets, e-mail and absolute-path scan | Done; two absolute local paths removed in this commit | `git ls-files` grep |
| 3 | CHANGELOG section | Done | `## [0.2.0]`, dated on release day |
| 4 | Version bump | Done | `CMakeLists.txt`, `CITATION.cff`, Doxyfile, `website/site.json` |
| 5 | Release notes | Done | `docs/release_notes/v0.2.0.md` |
| 6 | `check_version.py v0.2.0` | Pass | "version 0.2.0: consistent" |
| 7 | Benchmark smoke | Pass: 50/50 results verified | Performance claims cite commit `c7072df` (the scheduler change) and `reports/CHASE_LEV_DEQUES.md` |
| 8 | Maintainer approval (72 h, `GOVERNANCE.md`) | **Owner** | — |
| 9 | Signed tag and push | **Owner** | Commands below |
| 10 | Review the draft GitHub release, then publish | **Owner** | `release.yml` creates a draft |
| 11 | Deploy docs and website | **Owner decides**; Claude can run the deploy | — |

Also fixed during preparation: `examples/consumer` requested `find_package(Atlas 0.1)`, which (correctly, under `SameMinorVersion`) rejects 0.2.0. It now requests 0.2 by default. The vcpkg CI job passes `-DATLAS_REQUIRED_VERSION=0.1` until the overlay port is updated.

## Owner commands (step 9)

```powershell
git checkout main
git pull
git tag -s v0.2.0 -m "Atlas v0.2.0"
git push origin v0.2.0
```

If you have no signing key set up, use `git tag -a v0.2.0 -m "Atlas v0.2.0"` instead. v0.1.0's tag type is the precedent.

## After the tag exists (can be done by Claude on request)

1. **vcpkg overlay port:** set `"version": "0.2.0"` in `ports/atlas-hpc/vcpkg.json`, then compute the new SHA512 of the GitHub `v0.2.0` source archive and put it in `portfile.cmake`. Then remove `-DATLAS_REQUIRED_VERSION=0.1` from the vcpkg CI job.
2. **FetchContent references:** change `GIT_TAG v0.1.0` to `v0.2.0` in `README.md`, `docs/getting_started/quickstart.md`, `docs/installation/index.md` and `examples/fetchcontent/CMakeLists.txt`. These can't change before the tag exists, because CI fetches the tag.
3. `ecosystem/growth/EVALUATION_TASK.md`: switch `GIT_TAG main` to `v0.2.0`.
4. Redeploy the website.
5. Open the vcpkg upstream PR (`atlas-hpc`), as planned for after v0.2.0.
