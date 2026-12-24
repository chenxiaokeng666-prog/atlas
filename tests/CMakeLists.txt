# Atlas test suite (GoogleTest + CTest).

if(ATLAS_USE_SYSTEM_GTEST)
  find_package(GTest REQUIRED)
else()
  include(FetchContent)
  # Pinned release with verified SHA-256 (BSD-3-Clause license).
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

include(GoogleTest)

# atlas_add_test(<name> <label> <sources...>)
function(atlas_add_test name label)
  if(DEFINED ATLAS_TEST_TIMEOUT)
    set(_atlas_timeout ${ATLAS_TEST_TIMEOUT})
  else()
    set(_atlas_timeout 120)
  endif()
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE Atlas::atlas GTest::gtest_main)
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/numerical
                             ${CMAKE_CURRENT_SOURCE_DIR}/support)
  target_compile_definitions(${name} PRIVATE
    ATLAS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
  atlas_configure_target(${name})
  gtest_discover_tests(${name}
    PROPERTIES LABELS ${label} TIMEOUT ${_atlas_timeout}
    DISCOVERY_TIMEOUT 60)
endfunction()

atlas_add_test(atlas_test_core unit unit/test_core.cpp)
atlas_add_test(atlas_test_json unit unit/test_json_validity.cpp)
atlas_add_test(atlas_test_robustness unit unit/test_robustness.cpp)
atlas_add_test(atlas_test_properties_rtg unit unit/test_properties_runtime_graph.cpp)
atlas_add_test(atlas_test_memory unit unit/test_memory.cpp)
atlas_add_test(atlas_test_graph unit unit/test_graph.cpp)
atlas_add_test(atlas_test_profiling_backend unit unit/test_profiling_backend.cpp)
atlas_add_test(atlas_test_thread_pool concurrency concurrency/test_thread_pool.cpp)
# This test replaces the global operator new. Clang's ThreadSanitizer runtime
# defines the same symbols, so the two cannot be linked together.
if(NOT ATLAS_SANITIZER MATCHES "thread")
  atlas_add_test(atlas_test_post_allocation_failure concurrency
                 concurrency/test_post_allocation_failure.cpp)
endif()
atlas_add_test(atlas_test_parallel concurrency concurrency/test_parallel.cpp)
atlas_add_test(atlas_test_task_graph concurrency concurrency/test_task_graph.cpp)
atlas_add_test(atlas_test_dense numerical numerical/test_dense.cpp)
atlas_add_test(atlas_test_sparse numerical numerical/test_sparse.cpp)
atlas_add_test(atlas_test_solvers numerical numerical/test_solvers.cpp)
atlas_add_test(atlas_test_reference numerical numerical/test_reference.cpp)
atlas_add_test(atlas_test_properties_numeric numerical numerical/test_properties_numeric.cpp)
atlas_add_test(atlas_test_integration integration integration/test_integration.cpp)
atlas_add_test(atlas_test_regression regression regression/test_regression.cpp
                regression/test_audit_regressions.cpp regression/test_coverage_gaps.cpp)

# Fuzz-target corpus replay (all compilers). Coverage-guided fuzzing itself is
# built separately with ATLAS_BUILD_FUZZERS (see tests/fuzz/CMakeLists.txt).
atlas_add_test(atlas_test_fuzz_replay unit fuzz/test_fuzz_replay.cpp)
target_include_directories(atlas_test_fuzz_replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fuzz)
target_compile_definitions(atlas_test_fuzz_replay PRIVATE
  ATLAS_FUZZ_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus")

# Long-running stress tests are opt-in (they take minutes and are run by the
# dedicated stress workflow, never by the normal CI jobs).
if(ATLAS_BUILD_STRESS_TESTS)
  set(ATLAS_TEST_TIMEOUT 1800)
  atlas_add_test(atlas_test_stress stress stress/test_stress.cpp)
  unset(ATLAS_TEST_TIMEOUT)
endif()
