# Lab 2: Task graphs and the critical path

**Goal:** predict the best possible speed-up of a program from its task graph, then check it in a trace.

## Part A: Run it (10 min)

```sh
./build/examples/dataflow 2000000 trace.json
```

The source is `examples/advanced/dataflow.cpp`. Draw its task graph.

1. Write down the sequential time, parallel time and critical path.
2. Work out the largest possible speed-up: sequential time divided by critical path.

## Part B: Read the trace (20 min)

Open <https://ui.perfetto.dev> and load `trace.json`. The file is processed in your browser. Each row is one worker, except that row 0 collects tasks run by a thread outside the pool.

3. Which tasks overlap in time?
4. Which task takes longest? Can any other task run beside it?
5. Do gaps on a row mean the program is wrong?

## Part C: Improve it (30 min)

6. Removing bad readings is one task. Split it into eight, and add a step that joins the pieces. Check that the results still match the sequential run.
7. Did the critical path get shorter? Which task limits the program now?

<details>
<summary>Notes for instructors</summary>

- **1–2.** One run on an 8-core laptop gave 22.0 ms sequential, 13.6 ms parallel and a 13.5 ms critical path. The limit there is about 1.6 times, however many cores are used.
- **3–4.** Only `stats` and the `histogram` tasks can overlap. `load` and `clean` must run alone.
- **5.** No. A gap means that no task was ready for that worker.
- **6.** Each piece needs its own output vector. Joining them in order keeps the results identical.
- **7.** Generating the data (`load`) is usually the next limit. This is Amdahl's law.

</details>
