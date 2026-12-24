# A stand-alone project that pulls Atlas in with FetchContent: no install step.
#
#   cmake -S . -B build && cmake --build build && ./build/fetch_consumer
#
# CI tests the current checkout instead of the tag by passing
#   -DFETCHCONTENT_SOURCE_DIR_ATLAS=<path to the Atlas checkout>
# (a standard CMake override). Like examples/consumer, this directory is not
# part of Atlas's own build.
cmake_minimum_required(VERSION 3.21)
project(atlas_fetch_consumer LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(
  atlas
  GIT_REPOSITORY https://github.com/lokeshyarlagadda473/atlas.git
  GIT_TAG        v0.2.0
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(atlas)   # Atlas's tests, examples and benchmarks stay off

add_executable(fetch_consumer ../consumer/main.cpp)
target_link_libraries(fetch_consumer PRIVATE Atlas::atlas)
target_compile_features(fetch_consumer PRIVATE cxx_std_20)
