// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// C entry point for the WebAssembly build. Writes the features into `out` (40 doubles):
// duration, bpm, bpmConfidence, key, scale, keyStrength, tuningCents, lufs, lra,
// truePeakDb, samplePeakDb, rmsDb, crestFactor, centroidHz, rolloffHz, contrastDb,
// spectralFlux, tonalClarity, attackDensity, zeroCrossingRate, dynamicComplexity, chroma[12].
#include "sixstaraudio/analyzer.h"
#include <emscripten/emscripten.h>

extern "C" EMSCRIPTEN_KEEPALIVE void ssa_analyze(const float* left, const float* right, int n, float sampleRate, double* out) {
    const sixstaraudio::Features f = sixstaraudio::analyze(left, right, n, sampleRate);
    const double head[] = {
        f.duration, f.bpm, f.bpmConfidence, (double)f.key, (double)f.scale, f.keyStrength, f.tuningCents,
        f.integratedLufs, f.loudnessRange, f.truePeakDb, f.samplePeakDb, f.rmsDb, f.crestFactor,
        f.centroidHz, f.rolloffHz, f.contrastDb, f.spectralFlux, f.tonalClarity,
        f.attackDensity, f.zeroCrossingRate, f.dynamicComplexity,
    };
    int i = 0;
    for (double v : head) out[i++] = v;
    for (double c : f.chroma) out[i++] = c;
}
