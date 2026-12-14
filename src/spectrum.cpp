// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#include "spectrum.h"
#include <cmath>

namespace sixstaraudio {

void Spectrum::fft(int size) {
    for (int i = 1, j = 0; i < size; ++i) {
        int bit = size >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int len = 2; len <= size; len <<= 1) {
        const double ang = -2 * kPi / len;
        const float wr = (float)std::cos(ang), wi = (float)std::sin(ang);
        for (int i = 0; i < size; i += len) {
            float cr = 1.f, ci = 0.f;
            for (int k = 0; k < len / 2; ++k) {
                const int a = i + k, b = a + len / 2;
                const float xr = re[b] * cr - im[b] * ci;
                const float xi = re[b] * ci + im[b] * cr;
                re[b] = re[a] - xr; im[b] = im[a] - xi;
                re[a] += xr;        im[a] += xi;
                const float nr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = nr;
            }
        }
    }
}

void Spectrum::compute(const float* x, int size) {
    if (size > kMaxSize) size = kMaxSize;
    if (winSize_ != size) {
        double sum = 0;
        for (int i = 0; i < size; ++i) {
            const double t = (double)i / (size - 1);
            const double w = 0.5 - 0.5 * std::cos(2 * kPi * t);
            win_[i] = (float)w;
            sum += w;
        }
        winGain_ = (float)(sum / size);
        winSize_ = size;
    }
    for (int i = 0; i < size; ++i) { re[i] = x[i] * win_[i]; im[i] = 0.f; }
    fft(size);

    const int half = size / 2;
    const float k = 2.f / ((float)size * winGain_);
    for (int b = 0; b <= half; ++b) {
        const float m = std::sqrt(re[b] * re[b] + im[b] * im[b]);
        mag[b] = (b == 0 || b == half) ? m / ((float)size * winGain_) : m * k;
    }
}

} // namespace sixstaraudio
