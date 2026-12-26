# Copyright (c) 2026 SIA SixStarAudio
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
project(ssa_analyzer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(SSA_BUILD_TOOLS "Build the command-line analyzer" ON)
option(SSA_BUILD_TESTS "Build the calibration tests" ON)
option(SSA_BUILD_BENCH "Build the tempo/key benchmark runner" OFF)

add_library(ssa_analyzer
    src/analyzer.cpp
    src/temponet.cpp
    src/descriptors.cpp
    src/loudness.cpp
    src/spectrum.cpp
    src/tempokey.cpp
    src/keynet.cpp)
add_library(ssa::analyzer ALIAS ssa_analyzer)
target_include_directories(ssa_analyzer PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
if(MSVC)
    target_compile_options(ssa_analyzer PRIVATE /W4)
else()
    target_compile_options(ssa_analyzer PRIVATE -Wall -Wextra)
endif()

if(SSA_BUILD_TOOLS)
    add_executable(ssa-analyze tools/analyze.cpp)
    target_link_libraries(ssa-analyze PRIVATE ssa::analyzer)
    install(TARGETS ssa-analyze RUNTIME DESTINATION bin)
endif()

if(SSA_BUILD_TESTS)
    enable_testing()
    add_executable(calibration tests/calibration.cpp)
    target_link_libraries(calibration PRIVATE ssa::analyzer)
    add_test(NAME calibration COMMAND calibration)
endif()

if(SSA_BUILD_BENCH)
    find_package(Threads REQUIRED)
    add_executable(tempokey-bench bench/tempokey_bench.cpp)
    target_link_libraries(tempokey-bench PRIVATE ssa::analyzer Threads::Threads)
endif()

install(TARGETS ssa_analyzer ARCHIVE DESTINATION lib LIBRARY DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)

# Python module, built by scikit-build-core (pip install .)
if(SKBUILD)
    set_target_properties(ssa_analyzer PROPERTIES POSITION_INDEPENDENT_CODE ON)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter Development.Module ${SKBUILD_SABI_COMPONENT})
    find_package(nanobind CONFIG REQUIRED)
    nanobind_add_module(_core STABLE_ABI NB_STATIC python/core.cpp)
    target_link_libraries(_core PRIVATE ssa::analyzer)
    install(TARGETS _core LIBRARY DESTINATION ssa_analyzer)
endif()
