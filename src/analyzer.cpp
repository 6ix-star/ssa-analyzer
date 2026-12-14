// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#include "sixstaraudio/analyzer.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace sixstaraudio {

namespace {
double toDb(double v) { return v > 1e-10 ? 20.0 * std::log10(v) : -120.0; }
}

const char* keyName(int key) {
    static const char* const names[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return key >= 0 && key < 12 ? names[key] : "";
}

Features analyze(const float* left, const float* right, int n, float sr) {
    Features f;
    if (!left || n <= 0 || sr <= 0) return f;
    f.duration = n / (double)sr;

    std::vector<float> mono(left, left + n);
    if (right)
        for (int i = 0; i < n; ++i) mono[i] = (left[i] + right[i]) / 2.f;

    std::vector<float> low(resampledLength(n, sr));
    if (!low.empty()) {
        resample(mono.data(), n, sr, low.data());
        const TempoResult t = detectTempo(low.data(), (int)low.size());
        const KeyResult k = detectKey(low.data(), (int)low.size());
        f.bpm = t.bpm;
        f.bpmConfidence = t.confidence;
        f.key = k.key;
        f.scale = k.scale;
        f.keyStrength = k.strength;
        f.tuningCents = k.tuningCents;
    }

    // RMS of a stereo signal is the root of the mean channel energy.
    double energy = 0, peak = 0;
    const int channels = right ? 2 : 1;
    for (const float* ch : { left, right }) {
        if (!ch) continue;
        for (int i = 0; i < n; ++i) {
            energy += (double)ch[i] * ch[i];
            peak = std::max(peak, (double)std::fabs(ch[i]));
        }
    }
    const double rms = std::sqrt(energy / ((double)n * channels));
    f.rmsDb = toDb(rms);
    f.samplePeakDb = toDb(peak);
    f.crestFactor = rms > 1e-10 ? peak / rms : 1.0;

    f.integratedLufs = integratedLoudness(left, right, n, sr);
    f.loudnessRange = loudnessRange(left, right, n, sr);
    f.truePeakDb = toDb(std::max(truePeak(left, n), right ? truePeak(right, n) : 0.0));

    const SpectralShape s = spectralShape(mono.data(), n, sr);
    f.centroidHz = s.centroidHz;
    f.rolloffHz = s.rolloffHz;
    f.contrastDb = s.contrastDb;
    f.spectralFlux = s.flux;
    f.tonalClarity = s.clarity;
    std::copy(s.chroma, s.chroma + 12, f.chroma);

    f.attackDensity = attackDensity(mono.data(), n, sr);
    f.zeroCrossingRate = zeroCrossingRate(mono.data(), n);
    f.dynamicComplexity = dynamicComplexity(mono.data(), n, sr);
    return f;
}

} // namespace sixstaraudio
