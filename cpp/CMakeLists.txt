cmake_minimum_required(VERSION 3.10)

project(TUI-Art-Cpp VERSION 1.0)

# Set C++ Standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Emit compile_commands.json so clangd picks up the real flags (incl. -std=c++23)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Include directories
include_directories(include)

# Find all source files
file(GLOB_RECURSE SOURCES "src/*.cpp")

# Separate main.cpp from other sources to create a library
list(FILTER SOURCES EXCLUDE REGEX "src/main.cpp$")

# Create Library (Core Logic)
add_library(tui_lib ${SOURCES})
find_package(Threads REQUIRED)
find_package(TBB REQUIRED)
target_link_libraries(tui_lib Threads::Threads TBB::tbb)

# Create Main Executable
add_executable(tui_art src/main.cpp)
target_link_libraries(tui_art tui_lib)

# Compiler options
if(MSVC)
    target_compile_options(tui_lib PRIVATE /W4)
    target_compile_options(tui_art PRIVATE /W4)
else()
    target_compile_options(tui_lib PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(tui_art PRIVATE -Wall -Wextra -Wpedantic)
endif()

# SIMD selection for the ECS (include/ecs/simd), traits.hpp uses the widest set the flags enable.
#   NATIVE  everything the building machine's CPU supports (-march=native). The binary may not run
#           on an older CPU, pick an explicit mode to build for other machines
#   AVX512 / AVX256 / AVX128  that instruction set
#   NONE / DEFAULT  no SIMD flags, so scalar code unless the compiler's baseline target has AVX
# Change with e.g. cmake -B build -DSIMD_MODE=AVX256
set(SIMD_MODE "NATIVE" CACHE STRING "SIMD mode: NATIVE, AVX512, AVX256, AVX128, NONE, DEFAULT")
set_property(CACHE SIMD_MODE PROPERTY STRINGS NATIVE AVX512 AVX256 AVX128 NONE DEFAULT)
message(STATUS "SIMD_MODE: ${SIMD_MODE}")

function(apply_simd_mode target mode)
    if(mode STREQUAL "NATIVE")
        target_compile_options(${target} PRIVATE -march=native)
        target_compile_definitions(${target} PRIVATE SIMD_NATIVE)
    elseif(mode STREQUAL "AVX512")
        target_compile_options(${target} PRIVATE -mavx512f -mavx512dq)
        target_compile_definitions(${target} PRIVATE SIMD_AVX512)
    elseif(mode STREQUAL "AVX256")
        target_compile_options(${target} PRIVATE -mavx2)
        target_compile_definitions(${target} PRIVATE SIMD_AVX256)
    elseif(mode STREQUAL "AVX128")
        target_compile_options(${target} PRIVATE -mavx -msse4.2)
        target_compile_definitions(${target} PRIVATE SIMD_AVX128)
    elseif(mode STREQUAL "NONE")
        target_compile_definitions(${target} PRIVATE SIMD_NONE)
    elseif(mode STREQUAL "DEFAULT")
        # no extra flags
    else()
        message(FATAL_ERROR "Unknown SIMD_MODE: ${mode}")
    endif()
endfunction()

apply_simd_mode(tui_lib ${SIMD_MODE})
apply_simd_mode(tui_art ${SIMD_MODE})

# Testing Setup
enable_testing()

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/heads/main.zip
)
# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

file(GLOB_RECURSE TEST_SOURCES "tests/*.cpp")
add_executable(unit_tests ${TEST_SOURCES})
target_link_libraries(unit_tests tui_lib GTest::gtest_main)
apply_simd_mode(unit_tests ${SIMD_MODE})

gtest_discover_tests(unit_tests)
