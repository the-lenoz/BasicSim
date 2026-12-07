cmake_minimum_required(VERSION 3.24)
project(toyisa2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TOYISA_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

if(TOYISA_SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "TOYISA_SANITIZERS requires GCC or Clang")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_library(toyisa-core STATIC src/decoder.cpp src/machine.cpp)
target_include_directories(toyisa-core PUBLIC include)

add_executable(toyisa src/main.cpp)
target_link_libraries(toyisa PRIVATE toyisa-core)

add_library(toyisa-programs STATIC support/programs.cpp)
target_include_directories(toyisa-programs PUBLIC support)
target_link_libraries(toyisa-programs PUBLIC toyisa-core)

add_executable(toyisa-fixtures support/fixtures.cpp)
target_link_libraries(toyisa-fixtures PRIVATE toyisa-programs)

add_executable(toyisa-bench src/benchmark.cpp)
target_link_libraries(toyisa-bench PRIVATE toyisa-programs)

include(CTest)
if(BUILD_TESTING)
    add_executable(toyisa-tests tests/machine_tests.cpp)
    target_link_libraries(toyisa-tests PRIVATE toyisa-programs)
    foreach(suite instructions memory cache programs)
        add_test(NAME ${suite} COMMAND toyisa-tests ${suite})
    endforeach()

    set(fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
    add_test(NAME generate_fixtures COMMAND toyisa-fixtures "${fixture_dir}")
    set_tests_properties(generate_fixtures PROPERTIES FIXTURES_SETUP guest_images)
    foreach(cache_mode on off)
        add_test(NAME fib_cli_${cache_mode} COMMAND ${CMAKE_COMMAND}
            "-DSIMULATOR=$<TARGET_FILE:toyisa>"
            "-DIMAGE=${fixture_dir}/fib_10.bin"
            "-DCACHE_MODE=${cache_mode}"
            -DEXPECTED=55
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_exit.cmake")
        set_tests_properties(fib_cli_${cache_mode} PROPERTIES FIXTURES_REQUIRED guest_images)
    endforeach()
    add_test(NAME invalid_instruction_cli COMMAND ${CMAKE_COMMAND}
        "-DSIMULATOR=$<TARGET_FILE:toyisa>"
        "-DIMAGE=${fixture_dir}/illegal.bin"
        -DCACHE_MODE=on
        -DEXPECTED=2
        "-DDIAGNOSTIC=pc=0x00000000: illegal instruction"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_exit.cmake")
    set_tests_properties(invalid_instruction_cli PROPERTIES FIXTURES_REQUIRED guest_images)

    add_test(NAME benchmark_smoke COMMAND toyisa-bench --samples=1)
    set_tests_properties(benchmark_smoke PROPERTIES TIMEOUT 60)
endif()
