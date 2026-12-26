#!/usr/bin/env sh
# Copyright (c) 2026 SIA SixStarAudio
# SPDX-License-Identifier: MIT
# Builds the npm package's module: one ES module with the WebAssembly inlined, for browsers, workers and Node.
set -e
cd "$(dirname "$0")"
mkdir -p dist
em++ -O3 -msimd128 -std=c++17 -I../include \
    ../src/analyzer.cpp ../src/descriptors.cpp ../src/loudness.cpp ../src/spectrum.cpp ../src/tempokey.cpp ../src/keynet.cpp ../src/temponet.cpp \
    ../web/bindings.cpp \
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createModule -sENVIRONMENT=web,worker,node -sSINGLE_FILE=1 \
    -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=2GB \
    -sEXPORTED_FUNCTIONS=_ssa_analyze,_malloc,_free -sEXPORTED_RUNTIME_METHODS=HEAPF32,HEAPF64 \
    -o dist/analyzer.mjs
cp ../LICENSE LICENSE
echo "built npm/dist/analyzer.mjs"
