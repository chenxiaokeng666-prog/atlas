# Evaluation task (identical for every evaluator)

Everyone does the same three steps, so results can be compared. Time box: 45 minutes.

## Step 1 — Install (record the time it took)

Create an empty directory with this `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.21)
project(atlas_eval CXX)
set(CMAKE_CXX_STANDARD 20)
include(FetchContent)
FetchContent_Declare(atlas
  GIT_REPOSITORY https://github.com/lokeshyarlagadda473/atlas.git
  GIT_TAG v0.2.0)
FetchContent_MakeAvailable(atlas)
add_executable(eval main.cpp)
target_link_libraries(eval PRIVATE Atlas::atlas)
```

If you prefer, install through the vcpkg overlay port in `ports/atlas-hpc` instead.

## Step 2 — Run the reference program

Copy `main.cpp` from the [10-minute quickstart](../../docs/getting_started/quickstart.md). It contains a deterministic `parallel_reduce` and a conjugate-gradient solve on a 2-D Poisson problem.

Build and run it. Record:
- The printed sum.
- Whether CG converged, and after how many iterations.

**Check (optional):** run it twice with different thread counts. Is the sum bit-identical? Atlas promises bit-identical results for the same input, build and machine.

## Step 3 — Change one thing yourself

Pick one:

- **(a)** Replace the reduction with your own loop body, using `parallel_for` or `parallel_reduce`.
- **(b)** Solve a different matrix: `poisson_1d`, `convection_diffusion_1d`, or a Matrix Market file of yours.
- **(c)** Build a graph with `make_grid_2d` or `make_rmat` and run `bfs` or `pagerank`.

## Report

Answer the [feedback questions](FEEDBACK_FORM.md). Completing steps 1–2 counts as **activation**. Step 3 tells us whether Atlas is usable beyond copy-paste.
