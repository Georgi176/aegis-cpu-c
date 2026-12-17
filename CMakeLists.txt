cmake_minimum_required(VERSION 3.16)
project(aegis_cpu_c C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

add_library(aegis_cpu src/aegis_cpu.c)
target_include_directories(aegis_cpu PUBLIC include)

add_executable(aegis-cpu src/main.c)
target_link_libraries(aegis-cpu PRIVATE aegis_cpu)

enable_testing()
add_executable(test_aegis_cpu tests/test_aegis_cpu.c)
target_link_libraries(test_aegis_cpu PRIVATE aegis_cpu)
add_test(NAME aegis_cpu_unit_tests COMMAND test_aegis_cpu)
