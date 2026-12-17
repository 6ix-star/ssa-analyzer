// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#pragma once
#include "fft.h"

namespace ssa {

constexpr double kPi = 3.14159265358979323846;

// Hann-windowed amplitude spectrum, corrected for the window's coherent gain:
// a full-scale sine centred on a bin reads 1.0.
struct Spectrum {
    static constexpr int kMaxSize = 1 << 15;

    float re[kMaxSize];
    float im[kMaxSize];
    float mag[kMaxSize / 2 + 1];

    void compute(const float* x, int size);

private:
    float win_[kMaxSize];
    float winGain_ = 0.f;
    int   winSize_ = 0;
    // The real transform: a complex FFT half the size, then the split, whose twiddles
    // exp(-2πik/size) for k <= size/2 are tabulated for `splitSize_`.
    FastFft<kMaxSize / 2> half_;
    float splitRe_[kMaxSize / 2 + 1];
    float splitIm_[kMaxSize / 2 + 1];
    int   splitSize_ = 0;

    void fft(int size);
};

} // namespace ssa
