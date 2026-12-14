# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
project(sixstaraudio_analyzer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(SIXSTARAUDIO_BUILD_TOOLS "Build the command-line analyzer" ON)
option(SIXSTARAUDIO_BUILD_TESTS "Build the calibration tests" ON)
option(SIXSTARAUDIO_BUILD_BENCH "Build the tempo/key benchmark runner" OFF)

add_library(sixstaraudio_analyzer
    src/analyzer.cpp
    src/descriptors.cpp
    src/loudness.cpp
    src/spectrum.cpp
    src/tempokey.cpp)
add_library(sixstaraudio::analyzer ALIAS sixstaraudio_analyzer)
target_include_directories(sixstaraudio_analyzer PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
if(MSVC)
    target_compile_options(sixstaraudio_analyzer PRIVATE /W4)
else()
    target_compile_options(sixstaraudio_analyzer PRIVATE -Wall -Wextra)
endif()

if(SIXSTARAUDIO_BUILD_TOOLS)
    add_executable(sixstaraudio-analyze tools/analyze.cpp)
    target_link_libraries(sixstaraudio-analyze PRIVATE sixstaraudio::analyzer)
    install(TARGETS sixstaraudio-analyze RUNTIME DESTINATION bin)
endif()

if(SIXSTARAUDIO_BUILD_TESTS)
    enable_testing()
    add_executable(calibration tests/calibration.cpp)
    target_link_libraries(calibration PRIVATE sixstaraudio::analyzer)
    add_test(NAME calibration COMMAND calibration)
endif()

if(SIXSTARAUDIO_BUILD_BENCH)
    find_package(Threads REQUIRED)
    add_executable(tempokey-bench bench/tempokey_bench.cpp)
    target_link_libraries(tempokey-bench PRIVATE sixstaraudio::analyzer Threads::Threads)
endif()

install(TARGETS sixstaraudio_analyzer ARCHIVE DESTINATION lib LIBRARY DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
