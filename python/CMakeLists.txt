# Builds the atlas_hpc Python extension (driven by scikit-build-core; see
# pyproject.toml at the repository root).
cmake_minimum_required(VERSION 3.25)
project(atlas_hpc_python LANGUAGES CXX)

if(NOT SKBUILD)
  message(WARNING "Build the Python package with 'pip install .' from the repository root.")
endif()

# The Atlas static libraries are linked into a shared extension module.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(ATLAS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ATLAS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ATLAS_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(ATLAS_ENABLE_HARDENING OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/.. atlas EXCLUDE_FROM_ALL)

find_package(Python 3.9 REQUIRED COMPONENTS Interpreter Development.Module)
find_package(nanobind CONFIG REQUIRED)

nanobind_add_module(_atlas NB_STATIC src/atlas_module.cpp)
target_link_libraries(_atlas PRIVATE Atlas::atlas)
target_compile_features(_atlas PRIVATE cxx_std_20)

install(TARGETS _atlas LIBRARY DESTINATION atlas_hpc)
