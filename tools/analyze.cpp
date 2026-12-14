// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// sixstaraudio-analyze — print what a WAV file measures, as text or JSON.
//   sixstaraudio-analyze track.wav
//   sixstaraudio-analyze --json track.wav
#include "sixstaraudio/analyzer.h"
#include "wav.h"
#include <cmath>
#include <cstdio>
#include <string>

using namespace sixstaraudio;

static void printJson(const std::string& file, const Features& f) {
    std::printf("{\n  \"file\": \"%s\",\n  \"duration\": %.3f,\n", file.c_str(), f.duration);
    std::printf("  \"bpm\": %.2f,\n  \"bpm_confidence\": %.3f,\n", f.bpm, f.bpmConfidence);
    if (f.key >= 0) std::printf("  \"key\": \"%s %s\",\n", keyName(f.key), f.scale ? "minor" : "major");
    else std::printf("  \"key\": null,\n");
    std::printf("  \"key_strength\": %.3f,\n  \"tuning_cents\": %.1f,\n", f.keyStrength, f.tuningCents);
    std::printf("  \"lufs\": %.2f,\n  \"loudness_range\": %.2f,\n  \"true_peak_db\": %.2f,\n", f.integratedLufs, f.loudnessRange, f.truePeakDb);
    std::printf("  \"sample_peak_db\": %.2f,\n  \"rms_db\": %.2f,\n  \"crest_factor\": %.3f,\n", f.samplePeakDb, f.rmsDb, f.crestFactor);
    std::printf("  \"spectral_centroid\": %.1f,\n  \"spectral_rolloff\": %.1f,\n", f.centroidHz, f.rolloffHz);
    std::printf("  \"spectral_contrast\": %.2f,\n  \"spectral_flux\": %.5f,\n  \"tonal_clarity\": %.3f,\n", f.contrastDb, f.spectralFlux, f.tonalClarity);
    std::printf("  \"chroma\": [");
    for (int i = 0; i < 12; ++i) std::printf("%s%.4f", i ? ", " : "", f.chroma[i]);
    std::printf("],\n  \"attack_density\": %.3f,\n  \"zero_crossing_rate\": %.5f,\n  \"dynamic_complexity\": %.3f\n}\n",
                f.attackDensity, f.zeroCrossingRate, f.dynamicComplexity);
}

static void printText(const std::string& file, const Features& f) {
    std::printf("%s  (%.1f s)\n\n", file.c_str(), f.duration);
    std::printf("  tempo            %.2f BPM   confidence %.2f\n", f.bpm, f.bpmConfidence);
    if (f.key >= 0) std::printf("  key              %s %s   strength %.2f, tuning %+d cents\n", keyName(f.key), f.scale ? "minor" : "major", f.keyStrength, (int)std::lround(f.tuningCents));
    std::printf("  loudness         %.1f LUFS   range %.1f LU\n", f.integratedLufs, f.loudnessRange);
    std::printf("  peak             %.2f dBTP   sample %.2f dBFS, RMS %.1f dBFS, crest %.2f\n", f.truePeakDb, f.samplePeakDb, f.rmsDb, f.crestFactor);
    std::printf("  spectrum         centroid %.0f Hz, rolloff %.0f Hz, contrast %.1f dB, flux %.4f\n", f.centroidHz, f.rolloffHz, f.contrastDb, f.spectralFlux);
    std::printf("  tonal clarity    %.2f\n", f.tonalClarity);
    std::printf("  attacks          %.2f per second\n", f.attackDensity);
    std::printf("  dynamics         complexity %.2f dB, zero crossings %.4f\n", f.dynamicComplexity, f.zeroCrossingRate);
}

int main(int argc, char** argv) {
    bool json = false;
    std::string path;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--json") json = true;
        else path = a;
    }
    if (path.empty()) {
        std::fprintf(stderr, "usage: sixstaraudio-analyze [--json] file.wav\n");
        return 2;
    }
    Wav wav;
    std::string error;
    if (!readWav(path, wav, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    const Features f = analyze(wav.left.data(), wav.right.empty() ? nullptr : wav.right.data(), (int)wav.left.size(), wav.sampleRate);
    json ? printJson(path, f) : printText(path, f);
    return 0;
}
