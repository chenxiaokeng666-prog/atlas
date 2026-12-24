vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO lokeshyarlagadda473/atlas
  REF "v${VERSION}"
  SHA512 8aac07891614f4038df26bd1e63f3f84869c08fdfd31937da3ebedb1d9be2d629d7fed3486be0d64086a18e6836c26c69d7948c3a92db9044326d7f9639badb2
  HEAD_REF main
)

vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_cmake_configure(
  SOURCE_PATH "${SOURCE_PATH}"
  OPTIONS
    -DATLAS_BUILD_TESTS=OFF
    -DATLAS_BUILD_EXAMPLES=OFF
    -DATLAS_BUILD_BENCHMARKS=OFF
    -DATLAS_ENABLE_INSTALL=ON
    -DATLAS_MARCH_NATIVE=OFF
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME Atlas CONFIG_PATH lib/cmake/Atlas)

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
file(WRITE "${CURRENT_PACKAGES_DIR}/share/${PORT}/usage" [=[
atlas-hpc provides CMake targets:

  find_package(Atlas CONFIG REQUIRED)
  target_link_libraries(main PRIVATE Atlas::atlas)
]=])
