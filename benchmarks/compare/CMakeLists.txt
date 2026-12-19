# atlas-compare: Atlas versus OpenMP, oneTBB, Eigen and BLAS.
#
# Every external library is OPTIONAL. A missing library is reported as "not
# performed" in the benchmark output, never silently skipped. Libraries are
# found with find_package; if they are not installed they can be downloaded as
# pinned sources with -DATLAS_COMPARE_FETCH_DEPS=ON (explicit opt-in: this
# configure step contacts gitlab.com and github.com).
#
# BLAS is loaded at run time from a shared library given with --blas-lib (or
# ATLAS_BLAS_LIBRARY), so it needs no build-time dependency.

include(FetchContent)

option(ATLAS_COMPARE_FETCH_DEPS "Download pinned Eigen and oneTBB sources if they are not installed" OFF)

find_package(OpenMP COMPONENTS CXX)
find_package(Eigen3 3.3 CONFIG QUIET)
find_package(TBB CONFIG QUIET)

if(ATLAS_COMPARE_FETCH_DEPS)
  if(NOT TARGET Eigen3::Eigen)
    # Eigen 3.4.1 (MPL-2.0), tag commit d71c30c47858effcbd39967097a2d99ee48db464.
    # Header-only, so it is populated without add_subdirectory (SOURCE_SUBDIR).
    FetchContent_Declare(atlas_eigen
      URL https://gitlab.com/libeigen/eigen/-/archive/3.4.1/eigen-3.4.1.tar.gz
      URL_HASH SHA256=b93c667d1b69265cdb4d9f30ec21f8facbbe8b307cf34c0b9942834c6d4fdbe2
      SOURCE_SUBDIR atlas-header-only
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(atlas_eigen)
    add_library(atlas_eigen_headers INTERFACE)
    target_include_directories(atlas_eigen_headers SYSTEM INTERFACE ${atlas_eigen_SOURCE_DIR})
    add_library(Eigen3::Eigen ALIAS atlas_eigen_headers)
  endif()
  if(NOT TARGET TBB::tbb)
    # oneTBB v2023.2.0 (Apache-2.0), tag commit 41158a44ab3fb7ac5df7f99ef82626c87607447f.
    FetchContent_Declare(atlas_tbb
      URL https://github.com/uxlfoundation/oneTBB/archive/refs/tags/v2023.2.0.tar.gz
      URL_HASH SHA256=80cb62e62defeee67ea1885a6f72d97ac81404f8fde9cded62fb51524808a30c
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(TBB_TEST OFF CACHE BOOL "" FORCE)
    set(TBB_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(TBB_STRICT OFF CACHE BOOL "" FORCE)
    set(TBB_INSTALL OFF CACHE BOOL "" FORCE)
    set(TBB_FIND_PACKAGE OFF CACHE BOOL "" FORCE)
    # hwloc only enables oneTBB's optional topology-aware helper libraries.
    set(TBB_DISABLE_HWLOC_AUTOMATIC_SEARCH ON CACHE BOOL "" FORCE)
    # The Thread Composability Manager is an optional add-on that needs hwloc;
    # a cached TCM_BUILD=ON would make hwloc mandatory on re-configure.
    set(TCM_BUILD OFF CACHE BOOL "" FORCE)
    set(TCM_TEST OFF CACHE BOOL "" FORCE)
    # oneTBB is built as a shared library, whatever Atlas's own setting is.
    set(_atlas_saved_shared "${BUILD_SHARED_LIBS}")
    set(BUILD_SHARED_LIBS ON)
    FetchContent_MakeAvailable(atlas_tbb)
    set(BUILD_SHARED_LIBS "${_atlas_saved_shared}")
    if(MINGW AND TARGET tbb)
      # Older mingw-w64 headers lack this documented Windows constant, which
      # oneTBB's dynamic loader uses (value from winbase.h).
      target_compile_definitions(tbb PRIVATE LOAD_LIBRARY_SAFE_CURRENT_DIRS=0x00002000)
    endif()
  endif()
endif()

# Object libraries: each external library's code is isolated in its own
# translation unit with only the flags and definitions it needs.
add_library(compare_common OBJECT registry.cpp workloads_atlas.cpp impl_blas.cpp)
target_include_directories(compare_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(compare_common PUBLIC atlasbench ${CMAKE_DL_LIBS})
atlas_configure_target(compare_common)

add_library(compare_openmp OBJECT impl_openmp.cpp)
target_link_libraries(compare_openmp PUBLIC compare_common)
atlas_configure_target(compare_openmp)
if(OpenMP_CXX_FOUND)
  target_link_libraries(compare_openmp PUBLIC OpenMP::OpenMP_CXX)
endif()

add_library(compare_tbb OBJECT impl_tbb.cpp)
target_link_libraries(compare_tbb PUBLIC compare_common)
atlas_configure_target(compare_tbb)
if(TARGET TBB::tbb)
  target_link_libraries(compare_tbb PUBLIC TBB::tbb)
  target_compile_definitions(compare_tbb PRIVATE ATLAS_HAVE_TBB)
endif()

add_library(compare_eigen OBJECT impl_eigen.cpp)
target_link_libraries(compare_eigen PUBLIC compare_common)
atlas_configure_target(compare_eigen)
if(TARGET Eigen3::Eigen)
  target_link_libraries(compare_eigen PUBLIC Eigen3::Eigen)
  target_compile_definitions(compare_eigen PRIVATE ATLAS_HAVE_EIGEN)
  if(OpenMP_CXX_FOUND)
    # Lets Eigen's GEMM use OpenMP threads (controlled by Eigen::setNbThreads).
    target_link_libraries(compare_eigen PUBLIC OpenMP::OpenMP_CXX)
  endif()
endif()

# Third-party headers are not held to Atlas's warning policy.
foreach(_obj compare_tbb compare_eigen)
  target_compile_options(${_obj} PRIVATE
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wno-error>
    $<$<CXX_COMPILER_ID:MSVC>:/WX->)
endforeach()

add_executable(atlas-compare main_compare.cpp)
target_link_libraries(atlas-compare PRIVATE compare_common compare_openmp compare_tbb compare_eigen)
atlas_configure_target(atlas-compare)

# A shared oneTBB next to the executable (Windows has no rpath).
if(WIN32 AND TARGET TBB::tbb)
  add_custom_command(TARGET atlas-compare POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TBB::tbb> $<TARGET_FILE_DIR:atlas-compare>)
endif()

if(ATLAS_BUILD_TESTS)
  # Correctness smoke test: every available implementation runs once at the
  # smallest size and must pass its verification. Absent libraries are
  # reported, not failed.
  add_test(NAME benchmark.compare_smoke
    COMMAND atlas-compare --sizes small --threads 2 --warmup 0 --repetitions 1 --quiet
            --out ${CMAKE_CURRENT_BINARY_DIR}/smoke_results)
  set_tests_properties(benchmark.compare_smoke PROPERTIES LABELS benchmarks TIMEOUT 900)
endif()

# atlas-repro: the Atlas Reproducibility Benchmark (bitwise results across
# thread counts and runs, for Atlas, OpenMP and oneTBB).
add_executable(atlas-repro main_repro.cpp)
target_link_libraries(atlas-repro PRIVATE Atlas::atlas)
atlas_configure_target(atlas-repro)
target_compile_options(atlas-repro PRIVATE
  $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wno-error>
  $<$<CXX_COMPILER_ID:MSVC>:/WX->)
if(OpenMP_CXX_FOUND)
  target_link_libraries(atlas-repro PRIVATE OpenMP::OpenMP_CXX)
endif()
if(TARGET TBB::tbb)
  target_link_libraries(atlas-repro PRIVATE TBB::tbb)
  target_compile_definitions(atlas-repro PRIVATE ATLAS_HAVE_TBB)
endif()
if(WIN32 AND TARGET TBB::tbb)
  add_custom_command(TARGET atlas-repro POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TBB::tbb> $<TARGET_FILE_DIR:atlas-repro>)
endif()
if(ATLAS_BUILD_TESTS)
  # Atlas's determinism claim is checked on every CI run (exit 1 on failure).
  add_test(NAME benchmark.repro_smoke
    COMMAND atlas-repro --threads 1,2,3,4 --runs 2 --n 200000 --grid 48 --cg-iters 40)
  set_tests_properties(benchmark.repro_smoke PROPERTIES LABELS benchmarks TIMEOUT 300)
endif()
