set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/mps2_an500.ld)

add_executable(benchmark_m7.elf
    main.cpp
    startup_m7.S
    system_m7.c
)

target_link_libraries(benchmark_m7.elf PRIVATE simple_math)

target_compile_options(benchmark_m7.elf PRIVATE -O3)

target_link_options(benchmark_m7.elf PRIVATE
    -T${LINKER_SCRIPT}
    -Wl,-Map=${CMAKE_BINARY_DIR}/benchmark_m7.map
)
