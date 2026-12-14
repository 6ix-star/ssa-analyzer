// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#pragma once

namespace sixstaraudio {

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

    void fft(int size);
};

} // namespace sixstaraudio
