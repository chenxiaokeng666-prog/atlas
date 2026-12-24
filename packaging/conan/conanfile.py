"""Conan 2 recipe for Atlas (draft, not submitted to ConanCenter).

From the repository root:  conan create packaging/conan --version 0.2.0
"""

from conan import ConanFile
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, get
import os

required_conan_version = ">=2.0"


class AtlasHpcConan(ConanFile):
    name = "atlas-hpc"
    description = "C++20 parallel runtime with deterministic reductions, solvers and graph algorithms"
    license = "Apache-2.0"
    url = "https://github.com/lokeshyarlagadda473/atlas"
    homepage = "https://github.com/lokeshyarlagadda473/atlas"
    topics = ("hpc", "parallel", "thread-pool", "sparse", "graph")
    package_type = "static-library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"fPIC": [True, False]}
    default_options = {"fPIC": True}
    implements = ["auto_shared_fpic"]

    def layout(self):
        cmake_layout(self, src_folder="src")

    def validate(self):
        check_min_cppstd(self, 20)

    def source(self):
        get(self, **self.conan_data["sources"][self.version], strip_root=True)

    def generate(self):
        tc = CMakeToolchain(self)
        tc.cache_variables["ATLAS_BUILD_TESTS"] = False
        tc.cache_variables["ATLAS_BUILD_EXAMPLES"] = False
        tc.cache_variables["ATLAS_BUILD_BENCHMARKS"] = False
        tc.cache_variables["ATLAS_ENABLE_INSTALL"] = True
        tc.generate()
        CMakeDeps(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        copy(self, "LICENSE", self.source_folder, os.path.join(self.package_folder, "licenses"))
        CMake(self).install()

    def package_info(self):
        # Use the CMake package that Atlas installs, so targets match other install methods.
        self.cpp_info.set_property("cmake_find_mode", "none")
        self.cpp_info.builddirs = [os.path.join("lib", "cmake", "Atlas")]
