// Copyright (c) 2026 SIA SixStarAudio
// SPDX-License-Identifier: MIT
// ssa-analyzer — music analysis: tempo, key, loudness, spectral shape, dynamics.
#pragma once

#include <vector>

namespace ssa {

// ── everything at once ───────────────────────────────────────────────────────

struct Features {
    double duration = 0;            // seconds

    double bpm = 0;                 // 0 if no pulse was found
    double bpmConfidence = 0;       // 0.5 coin toss against the octave neighbours .. 1 certain
    int    key = -1;                // 0 = C .. 11 = B, -1 if nothing tonal was heard
    int    scale = 0;               // 0 major, 1 minor
    double keyStrength = 0;         // probability of the winning key among all 24
    double tuningCents = 0;         // reference pitch relative to A440

    double integratedLufs = -70;    // BS.1770-4
    double loudnessRange = 0;       // EBU Tech 3342, LU
    double truePeakDb = -120;       // BS.1770-4 Annex 2, dBTP
    double samplePeakDb = -120;
    double rmsDb = -120;
    double crestFactor = 1;         // peak / RMS, linear

    double centroidHz = 0;
    double rolloffHz = 0;           // 85% of the spectral energy lies below
    double contrastDb = 0;
    double spectralFlux = 0;
    double chroma[12] = {};         // pitch-class profile, C first, sums to 1
    double tonalClarity = 0;        // 0 flat chroma .. 1 purely diatonic

    double attackDensity = 0;       // onsets per second
    double zeroCrossingRate = 0;    // sign changes per sample
    double dynamicComplexity = 0;   // dB
};

// `right` may be null for a mono source. Any sample rate.
Features analyze(const float* left, const float* right, int n, float sampleRate);

const char* keyName(int key);       // "C", "C#", "D", "Eb", .. "B"

// ── tempo and key ────────────────────────────────────────────────────────────

// Both detectors run at this rate: a key lives below 4 kHz, a pulse below 5 kHz.
constexpr float kTempoKeyRate = 11025.f;

struct TempoKeyParams {
    int   keyFrame       = 4096;
    int   keyHop         = 1024;
    float minHz          = 55.f;
    float maxHz          = 3520.f;
    float bassMaxHz      = 220.f;
    bool  estimateTuning = true;
    int   harmonics      = 4;
    float harmDecay      = 0.6f;
    float peakFloorDb    = -60.f;
    float chromaGamma    = 0.5f;
    const float* keyWeights = nullptr;   // 48 numbers; null = the trained defaults
    float minorBias      = 1.8616f;
    bool  keyNet         = true;     // the trained network; false = the profile scores above

    int   onsetFrame     = 512;
    int   onsetHop       = 64;
    int   bands          = 24;
    float fluxGamma      = 100.f;
    float minBpm         = 50.f;
    float maxBpm         = 220.f;
    float priorBpm       = 120.f;
    float priorOctaves   = 1.f;
    int   pulses         = 8;
    bool  tempoNet       = true;     // the network picks the metrical level; false = the prior alone
    float stayBias       = 1.5f;     // how much it must prefer another level before the estimate moves
};

struct KeyResult {
    int   key = -1;
    int   scale = 0;
    float strength = 0;
    float tuningCents = 0;
    float chroma[12] = {};
    float bassChroma[12] = {};
};

struct TempoResult {
    float bpm = 0;
    float confidence = 0;
};

// Mono input at kTempoKeyRate.
KeyResult   detectKey(const float* x, int n, const TempoKeyParams& p = TempoKeyParams());
TempoResult detectTempo(const float* x, int n, const TempoKeyParams& p = TempoKeyParams());

// The spectrogram the key network reads: kKeyBands log magnitudes a frame, 24 a
// semitone from G1 up, centred on the measured tuning, 5 frames a second. Returns the
// number of frames; `out` holds frames x kKeyBands.
constexpr int kKeyBands = 136, kKeyCrop = 120, kKeyCropAt = 8;
constexpr int kKeyFrameSize = 4096, kKeyHopSize = 2205;
int keySpectrogram(const float* x, int n, float tuningCents, std::vector<float>& out);
// 24 scores (12 major, then 12 minor, tonic C first) from a spectrogram as above.
bool keyNet(const float* spec, int frames, float logits[24]);

// The spectrogram the tempo network reads: kTempoBands log mel magnitudes a frame, 21.5 frames a second.
constexpr int kTempoBands = 40, kTempoFrameSize = 1024, kTempoHopSize = 512;
int tempoSpectrogram(const float* x, int n, std::vector<float>& out);
// The tempo network's probabilities over kTempoBins tempi, 30 BPM upward, 36 an octave. False when the
// recording is too short (under 8 s) for it to have an opinion. lowAc is the autocorrelation of the
// onsets under 250 Hz, by lag in frames.
constexpr int kTempoBins = 120, kTempoLowLags = 32;
bool tempoNet(const float* x, int n, float probs[kTempoBins], float lowAc[kTempoLowLags]);
// The probability within a sixteenth of an octave of `bpm`.
float tempoMass(const float probs[kTempoBins], float bpm);

// Windowed-sinc resampling to kTempoKeyRate.
int  resampledLength(int n, float sampleRate);
void resample(const float* in, int n, float sampleRate, float* out);

// ── loudness ─────────────────────────────────────────────────────────────────

double integratedLoudness(const float* left, const float* right, int n, float sampleRate);
double loudnessRange(const float* left, const float* right, int n, float sampleRate);
double truePeak(const float* x, int n);   // linear

// ── spectral shape, rhythm, dynamics (mono) ──────────────────────────────────

struct SpectralShape {
    double centroidHz = 0;
    double rolloffHz = 0;
    double contrastDb = 0;
    double flux = 0;
    double chroma[12] = {};
    double clarity = 0;
    int    frames = 0;                // frames above -30 dBFS the shape was averaged over
};

SpectralShape spectralShape(const float* x, int n, float sampleRate);
double attackDensity(const float* x, int n, float sampleRate);
double zeroCrossingRate(const float* x, int n);
double dynamicComplexity(const float* x, int n, float sampleRate);

} // namespace ssa
