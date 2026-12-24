# Glossary

Short definitions of terms used across the Atlas documentation, each linking to the page that explains it in more depth. Terms are listed alphabetically.

**Arena** — A memory allocator that hands out pieces of one large block and frees them all at once, instead of freeing each allocation separately. See [Memory architecture](architecture/memory.md).

**BFS (breadth-first search)** — A graph traversal that visits vertices level by level, starting from a source vertex, so nearer vertices are visited first. See [Graph tutorial](tutorials/graph.md).

**CG (conjugate gradient)** — An iterative solver for symmetric positive definite sparse linear systems that improves an approximate solution one step at a time. See [Numerical tutorial](tutorials/numerical.md).

**Chase–Lev deque** — A lock-free double-ended queue: its owner pushes and pops at one end while other workers steal from the other end. Atlas uses it for tasks spawned by workers. See [ADR-0005](architecture/decisions/0005-chase-lev-deques.md).

**Connected components** — Groups of vertices in an undirected graph where every vertex in a group can reach every other. Atlas labels each component with the smallest vertex id in it. See [Graph tutorial](tutorials/graph.md).

**COO (coordinate format)** — A sparse matrix format that stores a list of (row, column, value) triples. It is convenient for building a matrix and is converted to CSR or CSC for computation. See [Numerical architecture](architecture/numerical.md).

**CSC (compressed sparse column)** — A sparse matrix format that stores the non-zero values grouped by column. See [Numerical architecture](architecture/numerical.md).

**CSR (compressed sparse row)** — A sparse matrix (or graph) format that stores the non-zero values grouped by row, with an index of where each row starts. See [Graph architecture](architecture/graph.md).

**Deterministic reduction** — A reduction (for example a sum) that gives bitwise-identical results for sequential execution and for any thread-pool size on the same build. See [ADR-0003](architecture/decisions/0003-deterministic-reductions.md).

**Execution policy** — The object that says how a parallel algorithm runs: sequentially or on a thread pool, with which schedule, grain size and cancellation token. See [Runtime tutorial](tutorials/runtime.md).

**GMRES** — An iterative solver for general (not necessarily symmetric) sparse linear systems. See [Numerical tutorial](tutorials/numerical.md).

**Grain size** — The number of loop iterations given to one task in a parallel loop. A grain of 0 lets Atlas pick a default. See [Runtime tutorial](tutorials/runtime.md).

**Jacobi preconditioner** — A simple preconditioner that divides each residual entry by the diagonal entry of the matrix. See [Numerical tutorial](tutorials/numerical.md).

**PageRank** — An algorithm that scores vertices of a graph by how many important vertices link to them, computed by repeated sparse updates until the scores settle. See [Graph tutorial](tutorials/graph.md).

**Preconditioner** — A transformation applied to a linear system so that an iterative solver converges in fewer iterations. See [Numerical architecture](architecture/numerical.md).

**Reduction** — Combining many values into one, for example summing an array or computing a dot product. See [Runtime architecture](architecture/runtime.md).

**Scheduler** — The runtime component that decides which worker runs which task and how idle workers find work. See [Scheduler architecture](architecture/scheduler.md).

**Speedup** — How much faster a parallel run is compared with the smallest measured thread count of the same configuration. See [Benchmarking](performance/benchmarking.md).

**SpMV (sparse matrix–vector product)** — Multiplying a sparse matrix by a dense vector; the main cost inside sparse solvers such as CG and GMRES. See [Numerical tutorial](tutorials/numerical.md).

**Task graph** — A set of tasks with declared dependencies, so that a task runs only after the tasks it depends on have finished. See [Task graphs](architecture/task_graphs.md).

**Thread pool** — A fixed set of worker threads that execute submitted tasks, avoiding the cost of creating a thread for each task. See [Runtime tutorial](tutorials/runtime.md).

**Work stealing** — A scheduling strategy where an idle worker takes pending tasks from the queue of a busy worker. See [Scheduler architecture](architecture/scheduler.md).
