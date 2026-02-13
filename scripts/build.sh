#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build/arm_m7"

conan profile detect --force
conan install "${ROOT_DIR}" \
  -pr:h "${ROOT_DIR}/profiles/armv7em" \
  -pr:b default \
  --build=missing \
  -of "${BUILD_DIR}"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="${ROOT_DIR}/cmake/toolchains/arm-gcc.cmake" \
  -DCMAKE_BUILD_TYPE=Release

cmake --build "${BUILD_DIR}" -j

arm-none-eabi-size "${BUILD_DIR}/src/firmware/benchmark_m7.elf"
