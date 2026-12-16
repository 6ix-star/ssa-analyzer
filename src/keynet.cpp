// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// The key network: a small convolutional net over a log-frequency spectrogram
// (after Korzeniowski & Widmer, EUSIPCO 2017), trained on GiantSteps MTG Key
// (bench/train_keynet.py). Plain C++, no runtime: the weights are a header.
#include "ssa/analyzer.h"
#include "spectrum.h"
#include "keynet_weights.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace ssa {

int keySpectrogram(const float* x, int n, float tuningCents, std::vector<float>& out) {
    out.clear();
    const int N = kKeyFrameSize, hop = kKeyHopSize;
    if (n < N) return 0;
    const float binHz = kTempoKeyRate / N;
    // Band b sits 2 bands a semitone from G1, so the crop at kKeyCropAt starts on C2.
    const double c2 = 440.0 * std::pow(2.0, tuningCents / 1200.0) * std::pow(2.0, (36 - 69) / 12.0);
    double centre[kKeyBands + 2];
    for (int b = 0; b < kKeyBands + 2; ++b) centre[b] = c2 * std::pow(2.0, (b - 1 - kKeyCropAt) / 24.0);

    auto sp = std::make_unique<Spectrum>();
    const int frames = (n - N) / hop + 1;
    out.resize((size_t)frames * kKeyBands);
    for (int f = 0; f < frames; ++f) {
        sp->compute(x + (size_t)f * hop, N);
        float* row = &out[(size_t)f * kKeyBands];
        for (int b = 0; b < kKeyBands; ++b) {
            // A triangle from the band below to the band above. Low bands are narrower
            // than a bin: there the spectrum is read between bins instead.
            const double lo = centre[b], mid = centre[b + 1], hi = centre[b + 2];
            double s = 0, w = 0;
            for (int k = (int)std::ceil(lo / binHz); k * binHz < hi && k < N / 2; ++k) {
                const double hz = k * binHz;
                const double t = hz < mid ? (hz - lo) / (mid - lo) : (hi - hz) / (hi - mid);
                s += t * sp->mag[k];
                w += t;
            }
            float v;
            if (w > 1.0) {
                v = (float)(s / w);
            } else {
                const double pos = mid / binHz;
                const int k = (int)pos;
                const float fr = (float)(pos - k);
                v = sp->mag[k] * (1 - fr) + sp->mag[k + 1] * fr;
            }
            row[b] = std::log(v + 1e-5f);
        }
    }
    return frames;
}

namespace {

inline float elu(float v) { return v > 0 ? v : std::expm1(v); }

// 5x5 convolution over (time, frequency) with zero padding, then ELU.
// in: [cin][T][F], out: [cout][T][F]; weights [cout][cin][5][5].
void conv5(const float* in, int cin, float* out, int cout, int T, int F, const float* w, const float* bias) {
    // Row by row, so the output row and the five input rows it reads stay in cache;
    // per element the sum runs over i, dt, df in the same order as a plain loop.
    for (int t = 0; t < T; ++t)
        for (int o = 0; o < cout; ++o) {
            float* dst = out + ((size_t)o * T + t) * F;
            for (int f = 0; f < F; ++f) dst[f] = bias[o];
            for (int i = 0; i < cin; ++i) {
                const float* k = w + ((size_t)o * cin + i) * 25;
                for (int dt = -2; dt <= 2; ++dt) {
                    if (t + dt < 0 || t + dt >= T) continue;
                    const float* src = in + ((size_t)i * T + t + dt) * F;
                    for (int df = -2; df <= 2; ++df) {
                        const float kv = k[(dt + 2) * 5 + df + 2];
                        const int f0 = std::max(0, -df), f1 = std::min(F, F - df);
                        for (int f = f0; f < f1; ++f) dst[f] += kv * src[f + df];
                    }
                }
            }
            for (int f = 0; f < F; ++f) dst[f] = elu(dst[f]);
        }
}

} // namespace

bool keyNet(const float* spec, int frames, float logits[24]) {
    const int T = frames, F = kKeyCrop, C = kKeyChannels;
    if (T < 1) return false;
    std::vector<float> a((size_t)C * T * F), b((size_t)C * T * F);

    // The crop, less its mean: the net hears the shape, not the level.
    double mean = 0;
    for (int t = 0; t < T; ++t)
        for (int f = 0; f < F; ++f) mean += spec[(size_t)t * kKeyBands + kKeyCropAt + f];
    mean /= (double)T * F;
    for (int t = 0; t < T; ++t)
        for (int f = 0; f < F; ++f) a[(size_t)t * F + f] = spec[(size_t)t * kKeyBands + kKeyCropAt + f] - (float)mean;

    conv5(a.data(), 1, b.data(), C, T, F, kConvW[0], kConvB[0]);
    for (int l = 1; l < kKeyConvLayers; ++l) {
        conv5(b.data(), C, a.data(), C, T, F, kConvW[l], kConvB[l]);
        std::swap(a, b);
    }

    // Per frame: all channels and bands to kKeyHidden units, ELU, then 24 scores;
    // the track's scores are their mean over frames.
    double sum[24] = {};
    float h[kKeyHidden];
    for (int t = 0; t < T; ++t) {
        for (int u = 0; u < kKeyHidden; ++u) {
            const float* w = kDenseW + (size_t)u * C * F;
            float s = kDenseB[u];
            for (int c = 0; c < C; ++c) {
                const float* x = b.data() + ((size_t)c * T + t) * F;
                const float* wc = w + (size_t)c * F;
                for (int f = 0; f < F; ++f) s += wc[f] * x[f];
            }
            h[u] = elu(s);
        }
        for (int k = 0; k < 24; ++k) {
            float s = kOutB[k];
            for (int u = 0; u < kKeyHidden; ++u) s += kOutW[k * kKeyHidden + u] * h[u];
            sum[k] += s;
        }
    }
    for (int k = 0; k < 24; ++k) logits[k] = (float)(sum[k] / T);
    return true;
}

} // namespace ssa
