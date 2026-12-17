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
// in: [cin][T][F], out: [16][T][F]; weights [16][cin][5][5]. The 16 output channels are
// summed side by side, four to a vector; each element still adds its terms in the plain
// loop's order (i, dt, df), so the sums are the same to the bit.
void conv5(const float* in, int cin, float* out, int T, int F, const float* w, const float* bias) {
    using namespace simd4;
    constexpr int C = 16;
    static_assert(kKeyChannels == C, "conv5 sums sixteen channels");
    std::vector<float> wt((size_t)cin * 25 * C);         // [i][dt][df][o]
    for (int o = 0; o < C; ++o)
        for (int i = 0; i < cin; ++i)
            for (int k = 0; k < 25; ++k) wt[((size_t)i * 25 + k) * C + o] = w[((size_t)o * cin + i) * 25 + k];
    const F4 b0 = load(bias), b1 = load(bias + 4), b2 = load(bias + 8), b3 = load(bias + 12);
    float acc[C];
    for (int t = 0; t < T; ++t) {
        const int dt0 = std::max(-2, -t), dt1 = std::min(2, T - 1 - t);
        for (int f = 0; f < F; ++f) {
            const int df0 = std::max(-2, -f), df1 = std::min(2, F - 1 - f);
            F4 a0 = b0, a1 = b1, a2 = b2, a3 = b3;
            for (int i = 0; i < cin; ++i)
                for (int dt = dt0; dt <= dt1; ++dt) {
                    const float* src = in + ((size_t)i * T + t + dt) * F + f;
                    const float* wk = wt.data() + ((size_t)i * 25 + (dt + 2) * 5 + 2) * C;
                    for (int df = df0; df <= df1; ++df) {
                        const F4 v = all(src[df]);
                        const float* q = wk + df * C;
                        a0 = add(a0, mul(load(q), v));
                        a1 = add(a1, mul(load(q + 4), v));
                        a2 = add(a2, mul(load(q + 8), v));
                        a3 = add(a3, mul(load(q + 12), v));
                    }
                }
            store(acc, a0); store(acc + 4, a1); store(acc + 8, a2); store(acc + 12, a3);
            for (int o = 0; o < C; ++o) out[((size_t)o * T + t) * F + f] = elu(acc[o]);
        }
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

    conv5(a.data(), 1, b.data(), T, F, kConvW[0], kConvB[0]);
    for (int l = 1; l < kKeyConvLayers; ++l) {
        conv5(b.data(), C, a.data(), T, F, kConvW[l], kConvB[l]);
        std::swap(a, b);
    }

    // Per frame: all channels and bands to kKeyHidden units, ELU, then 24 scores;
    // the track's scores are their mean over frames. The units are summed side by side,
    // each over (c, f) in the plain order.
    using namespace simd4;
    static_assert(kKeyHidden % 4 == 0, "dense units in fours");
    constexpr int U = kKeyHidden, V = U / 4;
    std::vector<float> wt((size_t)C * F * U);              // [c][f][u]
    for (int u = 0; u < U; ++u)
        for (int j = 0; j < C * F; ++j) wt[(size_t)j * U + u] = kDenseW[(size_t)u * C * F + j];
    double sum[24] = {};
    float h[U];
    for (int t = 0; t < T; ++t) {
        F4 acc[V];
        for (int v = 0; v < V; ++v) acc[v] = load(kDenseB + 4 * v);
        for (int c = 0; c < C; ++c) {
            const float* x = b.data() + ((size_t)c * T + t) * F;
            const float* wc = wt.data() + (size_t)c * F * U;
            for (int f = 0; f < F; ++f) {
                const F4 xv = all(x[f]);
                const float* q = wc + (size_t)f * U;
                for (int v = 0; v < V; ++v) acc[v] = add(acc[v], mul(load(q + 4 * v), xv));
            }
        }
        for (int v = 0; v < V; ++v) store(h + 4 * v, acc[v]);
        for (int u = 0; u < U; ++u) h[u] = elu(h[u]);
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
