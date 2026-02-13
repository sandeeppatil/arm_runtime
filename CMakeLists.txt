cmake_minimum_required(VERSION 3.24)
project(arm_m7_runtime LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(src/lib)
add_subdirectory(src/firmware)
