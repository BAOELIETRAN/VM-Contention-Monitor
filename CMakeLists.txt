# A CMake file describes how a C++ project should be built.
# == It generates scripts for other build automation tools.
# CMake generates build files (e.g., Makefiles, Ninja files, ...) - Makefiles build project.

# cmake version >= 3.14 (must)
# this project needs CMAKE version >= 3.14
cmake_minimum_required(VERSION 3.14)

# project declaration
# name: VM_MONITOR
# language: cxx - c++
# --> allow cmake to find a C++ compiler and set up C++ build rules
project(VM_MONITOR LANGUAGES CXX)

# set the project standard
# compile everything with C++ 23 (must)
# if our compiler doesn't support C++ 23 --> fail (instead of CMake silently fallback to C++ 17)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# write build/compile_commands.json --> VS Code IntelliSense uses the same include paths as the real build
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(OpenMP REQUIRED)

add_executable(branch bench/branch.cpp)
add_executable(chase bench/chase.cpp)
add_executable(l1_assoc bench/l1_assoc.cpp)
add_executable(probe_stability bench/probe_stability.cpp)
add_executable(thrasher bench/thrasher.cpp)
add_executable(stream bench/stream.cpp)
add_executable(bw_probe_stability bench/bw_probe_stability.cpp)
add_executable(tlb_stride bench/tlb_stride.cpp)
add_executable(tlb_chase bench/tlb_chase.cpp)
add_executable(numa_chase bench/numa_chase.cpp)

add_library(cache_probe daemon/cache_probe/cache_probe.cpp)
add_library(bw_probe daemon/bw_probe/bw_probe.cpp)
add_library(utils daemon/utils/utils.cpp)
target_include_directories(utils PUBLIC daemon/utils)
target_include_directories(cache_probe PUBLIC daemon/cache_probe)
target_include_directories(bw_probe PUBLIC daemon/bw_probe)
target_link_libraries(cache_probe PUBLIC utils)
target_link_libraries(bw_probe PUBLIC utils)
target_link_libraries(tlb_stride PUBLIC utils)
target_link_libraries(tlb_chase PUBLIC utils)
target_link_libraries(numa_chase PUBLIC utils)

target_compile_options(branch PRIVATE -O2 -Wall -Wextra)
target_compile_options(chase PRIVATE -O2 -Wall -Wextra)
target_compile_options(l1_assoc PRIVATE -O2 -Wall -Wextra)
target_compile_options(utils PRIVATE -O2 -Wall -Wextra)
target_compile_options(cache_probe PRIVATE -O2 -Wall -Wextra)
target_compile_options(bw_probe PRIVATE -O2 -Wall -Wextra)
target_compile_options(probe_stability PRIVATE -O2 -Wall -Wextra)
target_compile_options(thrasher PRIVATE -O2 -Wall -Wextra)
target_compile_options(stream PRIVATE -O2 -Wall -Wextra)
target_compile_options(bw_probe_stability PRIVATE -O2 -Wall -Wextra)
target_compile_options(tlb_stride PRIVATE -O2 -Wall -Wextra)
target_compile_options(tlb_chase PRIVATE -O2 -Wall -Wextra)
target_compile_options(numa_chase PRIVATE -O2 -Wall -Wextra)
target_link_libraries(probe_stability PRIVATE cache_probe)
target_link_libraries(bw_probe_stability PRIVATE bw_probe)
target_link_libraries(stream PRIVATE OpenMP::OpenMP_CXX)

# run the CMake file:
# cmake -S . -B build
# cmake --build build
# ./build/branch rand-branch 200
