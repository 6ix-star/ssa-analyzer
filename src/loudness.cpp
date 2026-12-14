// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Loudness after ITU-R BS.1770-4 and EBU Tech 3341/3342, and true peak after
// BS.1770-4 Annex 2.
#include "sixstaraudio/analyzer.h"
#include "spectrum.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace sixstaraudio {

namespace {

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double tick(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// The K-weighting filters, derived for the actual sample rate from their analog
// prototypes. The coefficients printed in BS.1770 are the 48 kHz case only.
struct KWeighting {
    Biquad shelf, highpass;

    explicit KWeighting(double fs) {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan(kPi * f0 / fs);
            const double Vh = std::pow(10.0, G / 20.0);
            const double Vb = std::pow(Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan(kPi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            highpass.b0 = 1.0; highpass.b1 = -2.0; highpass.b2 = 1.0;
            highpass.a1 = 2.0 * (K * K - 1.0) / a0;
            highpass.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }

    float operator()(float x) { return (float)highpass.tick(shelf.tick(x)); }
};

double toLufs(double meanSquare) { return -0.691 + 10.0 * std::log10(meanSquare + 1e-30); }

// Mean square of the K-weighted signal over `blockSec` blocks every `hopSec`,
// summed over channels. A mono source is one channel, not two copies of it.
std::vector<double> blockPower(const float* l, const float* r, int n, float sr, double blockSec, double hopSec) {
    std::vector<double> out;
    const int block = (int)std::lround(sr * blockSec);
    const int hop = (int)std::lround(sr * hopSec);
    if (block <= 0 || hop <= 0 || n < block) return out;

    KWeighting kl(sr), kr(sr);
    std::vector<float> ringL(block), ringR(r ? block : 0);
    int w = 0;
    double sum = 0;
    for (int i = 0; i < n; ++i) {
        const float xl = kl(l[i]);
        const float xr = r ? kr(r[i]) : 0.f;
        if (i >= block) sum -= (double)ringL[w] * ringL[w] + (r ? (double)ringR[w] * ringR[w] : 0.0);
        ringL[w] = xl;
        if (r) ringR[w] = xr;
        sum += (double)xl * xl + (double)xr * xr;
        if (++w == block) {
            // Re-summed once per block so rounding cannot creep over a long file.
            w = 0;
            sum = 0;
            for (int k = 0; k < block; ++k) sum += (double)ringL[k] * ringL[k] + (r ? (double)ringR[k] * ringR[k] : 0.0);
        }
        if (i + 1 >= block && (i + 1 - block) % hop == 0) out.push_back(std::max(sum, 0.0) / block);
    }
    return out;
}

} // namespace

double integratedLoudness(const float* l, const float* r, int n, float sr) {
    const std::vector<double> blocks = blockPower(l, r, n, sr, 0.4, 0.1);
    double sum = 0;
    int count = 0;
    for (double ms : blocks)
        if (toLufs(ms) > -70.0) { sum += ms; ++count; }
    if (!count) return -70.0;

    const double gate = toLufs(sum / count) - 10.0;
    double kept = 0;
    int keptCount = 0;
    for (double ms : blocks)
        if (toLufs(ms) > -70.0 && toLufs(ms) > gate) { kept += ms; ++keptCount; }
    return keptCount ? std::max(-70.0, toLufs(kept / keptCount)) : -70.0;
}

double loudnessRange(const float* l, const float* r, int n, float sr) {
    // 3 s blocks at 10 Hz (Tech 3342 V3), absolute gate, then a relative gate 20 LU
    // under the mean — not the 10 LU of the integrated measurement.
    const std::vector<double> blocks = blockPower(l, r, n, sr, 3.0, 0.1);
    if (blocks.size() < 2) return 0.0;
    double sum = 0;
    int count = 0;
    for (double ms : blocks)
        if (toLufs(ms) > -70.0) { sum += ms; ++count; }
    if (!count) return 0.0;

    const double gate = toLufs(sum / count) - 20.0;
    std::vector<float> kept;
    for (double ms : blocks) {
        const float lk = (float)toLufs(ms);
        if (lk > -70.f && lk > gate) kept.push_back(lk);
    }
    if (kept.size() < 2) return 0.0;
    std::sort(kept.begin(), kept.end());
    const int last = (int)kept.size() - 1;
    return kept[(int)(0.95 * last + 0.5)] - kept[(int)(0.10 * last + 0.5)];
}

double truePeak(const float* x, int n) {
    // 4x oversampling through a 48-tap Blackman-windowed sinc, each phase
    // normalised to unity gain. Outside the buffer the edge sample repeats:
    // zero padding would put a step at each end and the filter would ring over it.
    constexpr int kPhases = 4, kTaps = 12, kLen = kPhases * kTaps;
    float h[kPhases][kTaps];
    float gain = 0.f;
    for (int p = 0; p < kPhases; ++p) {
        double sum = 0;
        for (int k = 0; k < kTaps; ++k) {
            const int m = k * kPhases + p;
            const double t = (m - (kLen - 1) / 2.0) / kPhases;
            const double s = std::fabs(t) < 1e-9 ? 1.0 : std::sin(kPi * t) / (kPi * t);
            const double u = (double)m / (kLen - 1);
            const double win = 0.42 - 0.5 * std::cos(2 * kPi * u) + 0.08 * std::cos(4 * kPi * u);
            h[p][k] = (float)(s * win);
            sum += s * win;
        }
        if (sum > 1e-9) for (int k = 0; k < kTaps; ++k) h[p][k] = (float)(h[p][k] / sum);
        float g = 0.f;
        for (int k = 0; k < kTaps; ++k) g += std::fabs(h[p][k]);
        gain = std::max(gain, g);
    }

    auto at = [&](int i) { return x[std::min(n - 1, std::max(0, i))]; };
    float peak = 0.f;
    for (int i = 0; i < n; ++i) {
        // Skip windows that cannot beat the peak found so far: exact, not an estimate.
        float near = 0.f;
        for (int k = 0; k < kTaps; ++k) near = std::max(near, std::fabs(at(i - kTaps / 2 + k)));
        if (near * gain <= peak) continue;
        for (int p = 0; p < kPhases; ++p) {
            double acc = 0;
            for (int k = 0; k < kTaps; ++k) acc += (double)h[p][k] * at(i - kTaps / 2 + k);
            peak = std::max(peak, (float)std::fabs(acc));
        }
    }
    return peak;
}

} // namespace sixstaraudio
