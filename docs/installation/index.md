# Installation

## Requirements

| Requirement | Version | Notes |
|---|---|---|
| C++ compiler | GCC ≥ 11, Clang ≥ 15, MSVC 19.30+ (VS 2022) | C++20 with designated initializers, `<span>`, `<bit>`, `<memory_resource>` |
| CMake | ≥ 3.21 (≥ 3.25 to use presets) | `pip install cmake` provides a recent version on any platform |
| Build tool | Ninja recommended | `pip install ninja` |
| Python | ≥ 3.9 | only for helper scripts (standard library only) |
| Network | only when building tests | GoogleTest 1.15.2 is downloaded and verified by SHA-256 |

!!! warning "Verification status"
    CI builds and tests every commit on Linux (GCC 13, Clang 18), macOS (Apple Clang, arm64) and Windows (MSVC 2022), plus ASan+UBSan and ThreadSanitizer. The maintainer also builds locally with GCC (MSYS2 UCRT64) on Windows 11. Other compilers and platforms are untested.

## Build from source

```sh
git clone https://github.com/lokeshyarlagadda473/atlas atlas
cd atlas
cmake --preset release            # configure into build/release
cmake --build --preset release    # build libraries, tests, examples, benchmarks
ctest --preset release            # run the test suite
```

Without presets (CMake < 3.25):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### Build options

| Option | Default | Meaning |
|---|---|---|
| `ATLAS_BUILD_TESTS` | ON (top level) | Build the GoogleTest suite |
| `ATLAS_BUILD_EXAMPLES` | ON (top level) | Build examples (also run as tests) |
| `ATLAS_BUILD_BENCHMARKS` | ON (top level) | Build AtlasBench (`atlas-bench`) |
| `ATLAS_WARNINGS_AS_ERRORS` | OFF | `-Werror` / `/WX` |
| `ATLAS_ENABLE_HARDENING` | ON | Stack protector, `_FORTIFY_SOURCE`, `/guard:cf` |
| `ATLAS_SANITIZER` | empty | `address`, `undefined`, `address,undefined`, `thread` |
| `ATLAS_USE_SYSTEM_GTEST` | OFF | Use an installed GoogleTest instead of downloading |
| `BUILD_SHARED_LIBS` | OFF | Build shared libraries |

## Install

```sh
cmake --install build/release --prefix /opt/atlas
```

This installs headers to `include/atlas/`, static libraries (`libatlas_core.a`, …) to `lib/`, and the CMake package to `lib/cmake/Atlas/`.

## Use from CMake

```cmake
cmake_minimum_required(VERSION 3.21)
project(my_app CXX)
find_package(Atlas 0.2 REQUIRED)              # optionally: COMPONENTS runtime compute
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Atlas::atlas)
```

Configure with `-DCMAKE_PREFIX_PATH=/opt/atlas`. Individual components are available as `Atlas::core`, `Atlas::memory`, `Atlas::runtime`, `Atlas::profiling`, `Atlas::compute`, `Atlas::graph` and `Atlas::backend`; their dependencies are linked transitively.

The repository's `scripts/test/install_test.py --prefix /opt/atlas` performs exactly this check with a throw-away project.

## Use with FetchContent (no install step)

The quickest way to try Atlas from your own CMake project. CMake downloads and builds the library alongside your code; Atlas's tests, examples and benchmarks stay off.

```cmake
cmake_minimum_required(VERSION 3.21)
project(my_app CXX)

include(FetchContent)
FetchContent_Declare(atlas
  GIT_REPOSITORY https://github.com/lokeshyarlagadda473/atlas.git
  GIT_TAG        v0.2.0
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(atlas)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Atlas::atlas)
target_compile_features(my_app PRIVATE cxx_std_20)
```

A complete project is in [`examples/fetchcontent`](https://github.com/lokeshyarlagadda473/atlas/tree/main/examples/fetchcontent) and is built in CI on Linux, macOS and Windows. To use a local checkout instead of downloading, configure with `-DFETCHCONTENT_SOURCE_DIR_ATLAS=/path/to/atlas`.

## Use as a subproject

```cmake
add_subdirectory(third_party/atlas)   # tests/examples/benchmarks default OFF when not top level
target_link_libraries(my_app PRIVATE Atlas::atlas)
```

## Package managers

Atlas is **not** yet available from vcpkg, Conan or system package managers. Recipes are planned for v0.2.0.
