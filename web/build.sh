#!/usr/bin/env sh
# Copyright (c) 2026 SIA SixStarAudio
# SPDX-License-Identifier: MIT
# Builds web/analyzer.js + web/analyzer.wasm with Emscripten (emcc on PATH).
set -e
cd "$(dirname "$0")"
em++ -O3 -msimd128 -std=c++17 -I../include \
    ../src/analyzer.cpp ../src/descriptors.cpp ../src/loudness.cpp ../src/spectrum.cpp ../src/tempokey.cpp ../src/keynet.cpp ../src/temponet.cpp \
    bindings.cpp \
    -sMODULARIZE=1 -sEXPORT_NAME=createAnalyzer -sENVIRONMENT=worker \
    -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=2GB \
    -sEXPORTED_FUNCTIONS=_ssa_analyze,_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPF32,HEAPF64 \
    -o analyzer.js
echo "built web/analyzer.js and web/analyzer.wasm"
