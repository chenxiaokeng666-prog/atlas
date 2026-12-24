# Lab 1: Why does my parallel sum change?

**Goal:** explain why a parallel sum can give different answers, and measure it.

## Part A: By hand (10 min)

With `double` values `a = 1e16`, `b = -1e16` and `c = 1`:

1. Work out `(a + b) + c` and `a + (b + c)`.
2. Check both in a short program. Which mathematical law does floating-point addition break?

## Part B: Measure (20 min)

```sh
cmake -S . -B build/compare -DCMAKE_BUILD_TYPE=Release -DATLAS_BUILD_COMPARE=ON
cmake --build build/compare --target atlas-repro
./build/compare/benchmarks/compare/atlas-repro --threads 1,2,4 --runs 5
```

3. Which methods gave one answer? Which gave several?
4. For the methods that varied, how large was the relative difference?

## Part C: Fix it yourself (30 min)

5. Using `std::thread`, write a sum that splits the data into **one piece per thread**. Compare 1, 2 and 4 threads bit for bit.
6. Change it to use a **fixed number of pieces**, combined from left to right. Compare again.
7. Your second version is repeatable. Is it more accurate? Describe a test that would tell you.

<details>
<summary>Notes for instructors</summary>

- **1–2.** The results are 1 and 0. Near 1e16 the gap between neighbouring doubles is 2, so `-1e16 + 1` rounds back to `-1e16`. Addition is not associative.
- **3–4.** Atlas and oneTBB's `parallel_deterministic_reduce` should give one answer. Default OpenMP and oneTBB reductions usually vary. Methods that are not installed are shown as "not built".
- **5–6.** In the first version the boundaries depend on the thread count, so the rounding does too. In the second they do not.
- **7.** No. Compare both with a higher-precision or compensated sum.

</details>
