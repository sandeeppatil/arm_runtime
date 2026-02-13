from conan import ConanFile
from conan.tools.cmake import CMakeToolchain, CMakeDeps


class ArmM7RuntimeConan(ConanFile):
    name = "arm-m7-runtime"
    version = "0.1.0"
    settings = "os", "arch", "compiler", "build_type"

    def generate(self):
        deps = CMakeDeps(self)
        deps.generate()

        tc = CMakeToolchain(self)
        tc.generate()
