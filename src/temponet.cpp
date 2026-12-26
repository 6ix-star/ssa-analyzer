// Copyright (c) 2026 SIA SixStarAudio
// SPDX-License-Identifier: MIT
// The tempo network's input, and the onset bands the octave chooser was studied with.
#include "ssa/analyzer.h"
#include "spectrum.h"
#include "simd4.h"
#include "temponet_weights.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace ssa {

int tempoSpectrogram(const float* x, int n, std::vector<float>& out) {
    out.clear();
    constexpr int N = kTempoFrameSize, hop = kTempoHopSize, B = kTempoBands;
    if (n < N) return 0;
    const float binHz = kTempoKeyRate / N;
    // B triangles evenly spaced on the mel scale, 30 Hz .. 5 kHz.
    const double lo = 2595.0 * std::log10(1 + 30.0 / 700), hi = 2595.0 * std::log10(1 + 5000.0 / 700);
    double edge[B + 2];
    for (int b = 0; b < B + 2; ++b)
        edge[b] = 700.0 * (std::pow(10.0, (lo + (hi - lo) * b / (B + 1)) / 2595.0) - 1) / binHz;   // in bins
    auto sp = std::make_unique<Spectrum>();
    const int frames = (n - N) / hop + 1;
    out.resize((size_t)frames * B);
    for (int f = 0; f < frames; ++f) {
        sp->compute(x + (size_t)f * hop, N);
        for (int b = 0; b < B; ++b) {
            const double a = edge[b], m = edge[b + 1], c = edge[b + 2];
            double s = 0, w = 0;
            for (int k = (int)std::ceil(a); k < c && k <= N / 2; ++k) {
                const double t = k < m ? (k - a) / (m - a) : (c - k) / (c - m);
                s += t * sp->mag[k];
                w += t;
            }
            out[(size_t)f * B + b] = std::log1p((float)(w > 0 ? s / w : sp->mag[(int)(m + 0.5)]) * 1000.f);
        }
    }
    return frames;
}

namespace {

inline float elu(float v) { return v > 0 ? v : std::expm1(v); }

constexpr int kMaxFrames = 2048, kMults = 8;
constexpr double kMult[kMults] = { 1.0 / 3, 0.5, 2.0 / 3, 1, 1.5, 2, 3, 4 };
inline double gridBpm(int b) { return 30.0 * std::pow(2.0, b / 36.0); }

// y[co][t] += sum over ci of w[co][ci] * x[ci][t] + bias[co]
void pointwise(const float* x, int cin, float* y, int cout, int T, const float* w, const float* bias) {
    for (int o = 0; o < cout; ++o) {
        float* row = y + (size_t)o * T;
        for (int t = 0; t < T; ++t) row[t] = bias[o];
        for (int i = 0; i < cin; ++i) {
            const float k = w[o * cin + i];
            const float* src = x + (size_t)i * T;
            for (int t = 0; t < T; ++t) row[t] += k * src[t];
        }
    }
}

// Five taps along the last axis, zero padded, `dil` apart; one input channel per (o, i) pair.
void taps5(const float* src, float* dst, int T, const float* k, int dil) {
    for (int j = 0; j < 5; ++j) {
        const int at = (j - 2) * dil;
        const float w = k[j];
        for (int t = std::max(0, -at), e = std::min(T, T - at); t < e; ++t) dst[t] += w * src[t + at];
    }
}

void depthwise(const float* x, float* y, int C, int T, const float* w, const float* bias) {
    for (int c = 0; c < C; ++c) {
        float* row = y + (size_t)c * T;
        for (int t = 0; t < T; ++t) row[t] = bias[c];
        taps5(x + (size_t)c * T, row, T, w + 5 * c, 1);
    }
}

} // namespace

float tempoMass(const float probs[kTempoBins], float bpm) {
    float s = 0;
    for (int b = 0; b < kTempoBins; ++b)
        if (std::fabs(std::log2(gridBpm(b) / bpm)) <= 0.06) s += probs[b];
    return s;
}

bool tempoNet(const float* x, int n, float probs[kTempoBins], float lowAc[kTempoLowLags]) {
    constexpr int B = kTempoBands, C = kTempoCh, H = kTempoHid;
    const int use = std::min(n, kTempoFrameSize + (kMaxFrames - 1) * kTempoHopSize);
    std::vector<float> mel;
    const int T = tempoSpectrogram(x, use, mel);
    if (T < 172) return false;

    {
        std::vector<float> flux((size_t)T - 1, 0.f);
        double mean = 0;
        for (int t = 1; t < T; ++t) {
            float s = 0;
            for (int b = 0; b < 5; ++b)
                s += std::max(0.f, std::expm1(mel[(size_t)t * kTempoBands + b]) - std::expm1(mel[(size_t)(t - 1) * kTempoBands + b]));
            flux[t - 1] = s;
            mean += s;
        }
        mean /= T - 1;
        for (auto& v : flux) v -= (float)mean;
        for (int lag = 0; lag < kTempoLowLags; ++lag) {
            double s = 0;
            for (int t = 0; t + lag < T - 1; ++t) s += (double)flux[t] * flux[t + lag];
            lowAc[lag] = (float)(s / (T - 1 - lag));
        }
    }

    double mean = 0;
    for (float v : mel) mean += v;
    mean /= (double)mel.size();
    std::vector<float> in((size_t)B * T), a((size_t)2 * C * T), b((size_t)2 * C * T);
    for (int t = 0; t < T; ++t)
        for (int m = 0; m < B; ++m) in[(size_t)m * T + t] = mel[(size_t)t * B + m] - (float)mean;

    pointwise(in.data(), B, a.data(), 2 * C, T, kT1W, kT1B);
    for (float& v : a) v = elu(v);
    depthwise(a.data(), b.data(), 2 * C, T, kT2W, kT2B);
    pointwise(b.data(), 2 * C, a.data(), C, T, kT3W, kT3B);
    for (int i = 0; i < C * T; ++i) a[i] = elu(a[i]);
    depthwise(a.data(), b.data(), C, T, kT4W, kT4B);
    pointwise(b.data(), C, a.data(), C, T, kT5W, kT5B);
    for (int i = 0; i < C * T; ++i) a[i] = std::max(0.f, a[i]);

    // Every channel's mean, spread and autocorrelation.
    const int maxLag = std::min(T - 1, (int)std::ceil(60.0 * kTempoKeyRate / kTempoHopSize / 30.0 * 4) + 2);
    std::vector<float> ac((size_t)C * (maxLag + 1)), stat(2 * C), z(T);
    for (int c = 0; c < C; ++c) {
        const float* row = &a[(size_t)c * T];
        double m = 0, v = 0;
        for (int t = 0; t < T; ++t) m += row[t];
        m /= T;
        for (int t = 0; t < T; ++t) v += (row[t] - m) * (row[t] - m);
        const double sd = std::sqrt(v / T);
        stat[c] = (float)m;
        stat[C + c] = (float)sd;
        for (int t = 0; t < T; ++t) z[t] = (float)((row[t] - m) / (sd + 0.1));
        for (int l = 0; l <= maxLag; ++l) {
            using namespace simd4;
            F4 acc = all(0.f);
            int t = 0;
            for (; t + 4 <= T - l; t += 4) acc = add(acc, mul(load(&z[t]), load(&z[t + l])));
            float part[4];
            store(part, acc);
            float s = part[0] + part[1] + part[2] + part[3];
            for (; t < T - l; ++t) s += z[t] * z[t + l];
            ac[(size_t)c * (maxLag + 1) + l] = s;
        }
    }

    // The head's input, [features][tempo bins]: the autocorrelation at multiples of each
    // tempo's period, its place on the tempo axis, and the channel statistics.
    constexpr int In = C * kMults + 1 + 2 * C, K = kTempoBins;
    std::vector<float> feat((size_t)In * K), h((size_t)H * K), h2((size_t)H * K);
    for (int k = 0; k < K; ++k) {
        const double period = 60.0 * kTempoKeyRate / kTempoHopSize / gridBpm(k);
        for (int mi = 0; mi < kMults; ++mi) {
            const float lag = (float)(period * kMult[mi]);
            const int i = (int)lag;
            const float f = lag - i;
            const bool ok = i + 1 < T * 3 / 4 && i + 1 <= maxLag;
            for (int c = 0; c < C; ++c) {
                float val = 0;
                if (ok) {
                    const float* r = &ac[(size_t)c * (maxLag + 1)];
                    val = (r[i] * (1 - f) + r[i + 1] * f) / std::max(8.f, T - lag);
                }
                feat[(size_t)(mi * C + c) * K + k] = val;
            }
        }
        feat[(size_t)(C * kMults) * K + k] = (float)std::log2(gridBpm(k) / 120.0);
        for (int s = 0; s < 2 * C; ++s) feat[(size_t)(C * kMults + 1 + s) * K + k] = stat[s];
    }
    pointwise(feat.data(), In, h.data(), H, K, kHInW, kHInB);
    for (float& v : h) v = elu(v);
    for (int l = 0; l < kTempoDepth; ++l) {
        for (int o = 0; o < H; ++o) {
            float* row = &h2[(size_t)o * K];
            for (int k = 0; k < K; ++k) row[k] = kHB[l][o];
            for (int i = 0; i < H; ++i) taps5(&h[(size_t)i * K], row, K, kHW[l] + (size_t)(o * H + i) * 5, 1 << l);
        }
        for (float& v : h2) v = elu(v);
        h.swap(h2);
    }
    float score[K];
    pointwise(h.data(), H, score, 1, K, kHOutW, kHOutB);
    const float top = *std::max_element(score, score + K);
    double sum = 0;
    for (int k = 0; k < K; ++k) sum += probs[k] = std::exp(score[k] - top);
    for (int k = 0; k < K; ++k) probs[k] = (float)(probs[k] / sum);
    return true;
}

} // namespace ssa
