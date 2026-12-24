# 10-minute quickstart

You need a C++20 compiler (GCC 11+, Clang 15+, Apple Clang 15+ or MSVC 2022), CMake 3.21 or newer, git and an internet connection. No install step: CMake downloads and builds Atlas for you.

## 1. Make a project (2 minutes)

Create an empty folder with two files.

`CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.21)
project(hello_atlas LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(atlas
  GIT_REPOSITORY https://github.com/lokeshyarlagadda473/atlas.git
  GIT_TAG        v0.2.0
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(atlas)

add_executable(hello main.cpp)
target_link_libraries(hello PRIVATE Atlas::atlas)
target_compile_features(hello PRIVATE cxx_std_20)
```

`main.cpp`

```cpp
#include <atlas/atlas.hpp>
#include <iostream>

int main() {
  atlas::runtime::ThreadPool pool;                    // one worker per hardware thread
  const atlas::runtime::ExecutionPolicy par(pool);

  // Sum of i*i for i in [0, 10'000'000), in parallel. The result is the same
  // for every thread count (see "Reproducibility" in Known limitations).
  const double s = atlas::runtime::parallel_reduce(
      par, std::size_t{0}, std::size_t{10'000'000}, 0.0,
      [](std::size_t b, std::size_t e, double acc) {
        for (std::size_t i = b; i < e; ++i) acc += double(i) * double(i);
        return acc;
      },
      [](double a, double b) { return a + b; });

  // Solve a 2-D Poisson problem with conjugate gradients.
  auto a = atlas::compute::poisson_2d(128, 128);
  atlas::compute::Vector rhs(a.rows(), 1.0), x(a.rows(), 0.0);
  auto r = atlas::compute::conjugate_gradient(par, atlas::compute::CsrOperator(a), rhs, x);

  std::cout << "sum = " << s << "\nCG converged = " << r.converged()
            << " after " << r.iterations << " iterations\n";
}
```

## 2. Build (about 1 minute; the first build compiles Atlas)

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## 3. Run

| Platform | Command |
|---|---|
| Linux, macOS | `./build/hello` |
| Windows, Visual Studio generator | `build\Release\hello.exe` |
| Windows, Ninja or MinGW | `build\hello.exe` |

You should see the sum and `CG converged = 1`.

## 4. Where next

- Change the thread count: `atlas::runtime::ThreadPool pool({.num_threads = 4});`
- [Tutorials](../tutorials/index.md): runtime, memory, numerical, graph, profiling, benchmarking.
- [Thread-safety guide](../guides/thread_safety.md): what you may call from which thread.
- [Known limitations and comparisons](../known_limitations.md): read this before choosing Atlas.
- Hit a problem? See [Troubleshooting](../troubleshooting.md), then please [open an issue](https://github.com/lokeshyarlagadda473/atlas/issues/new/choose) — install problems are fixed first.
