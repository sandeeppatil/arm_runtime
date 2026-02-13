add_library(simple_math STATIC
    simple_math.cpp
)

target_include_directories(simple_math PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(simple_math PRIVATE -O3)
