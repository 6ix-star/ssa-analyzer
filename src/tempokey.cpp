// Copyright (c) 2026 SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Tempo and key.
//
// Key: spectral peaks, the tuning measured from them, and a pitch-class profile
// summed over each peak's possible fundamentals (Gómez 2006) — one for the full
// range and one for the bass register. The 24 keys are scored by weights trained
// discriminatively on the GiantSteps MTG Key set (bench/train.py); published
// profiles come from classical and folk music and hear beats as major.
//
// Tempo: log-compressed band-wise spectral flux (Klapuri 1999; Böck & Widmer 2013),
// its autocorrelation read at each period's multiples so a period is scored by the
// whole pulse train (Percival & Tzanetakis 2014), a log-normal tempo prior to settle
// the octave (Ellis 2007), and the winner refined against its far multiples.
#include "ssa/analyzer.h"
#include "spectrum.h"
#include "keynet_weights.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace ssa {

namespace {

// 499 tracks of GiantSteps MTG Key, softmax over the 24 candidates, L2 1e-3.
// Rows: treble major, treble minor, bass major, bass minor; tonic first.
const float kTrainedWeights[48] = {
     4.06010f, -2.11717f,  0.08279f, -2.47824f,  3.85061f, -0.84081f, -2.71385f,  2.96911f, -2.06051f, -0.80042f, -0.93380f,  0.85396f,
     3.85575f, -1.61678f, -0.59721f,  1.53774f,  0.60707f, -0.92770f, -2.16844f,  3.96731f, -2.10916f, -2.39652f,  1.07292f, -2.31711f,
     1.45154f,  0.56598f, -0.60545f, -0.21155f, -1.11337f,  1.09966f,  0.02993f,  0.28079f, -0.75980f,  0.22925f, -0.79332f, -0.14333f,
     0.73542f,  0.27381f, -0.86478f, -0.43505f, -0.13524f, -0.69833f,  0.74652f, -0.44308f,  0.34460f,  0.25110f, -0.41248f,  0.85539f,
};

// Chroma rotated to `tonic`, centred and scaled to unit length, dotted with `w`.
float unitDot(const float* c, int tonic, const float* w) {
    double m = 0;
    for (int i = 0; i < 12; ++i) m += c[i];
    m /= 12;
    double n = 0, d = 0;
    for (int i = 0; i < 12; ++i) {
        const double v = c[(tonic + i) % 12] - m;
        n += v * v;
        d += v * w[i];
    }
    return n > 0 ? (float)(d / std::sqrt(n)) : 0.f;
}

struct Peak { float hz, amp; };

// Local maxima within `floorDb` of the frame's loudest, placed between bins by a
// parabola through the log magnitudes.
void findPeaks(const Spectrum& sp, int size, float sr, float loHz, float hiHz, float floorDb,
               std::vector<Peak>& out) {
    out.clear();
    const int half = size / 2;
    const float binHz = sr / size;
    const int lo = std::max(2, (int)(loHz / binHz) - 1);
    const int hi = std::min(half - 2, (int)(hiHz / binHz) + 1);
    float top = 0.f;
    for (int k = lo; k <= hi; ++k) top = std::max(top, sp.mag[k]);
    if (top <= 1e-9f) return;
    const float floor = top * std::pow(10.f, floorDb / 20.f);
    for (int k = lo; k <= hi; ++k) {
        const float b = sp.mag[k];
        if (b < floor || b <= sp.mag[k - 1] || b < sp.mag[k + 1]) continue;
        const float la = std::log(sp.mag[k - 1] + 1e-12f), lb = std::log(b + 1e-12f), lc = std::log(sp.mag[k + 1] + 1e-12f);
        const float den = la - 2 * lb + lc;
        const float d = den < 0 ? 0.5f * (la - lc) / den : 0.f;
        const float hz = (k + d) * binHz;
        if (hz < loHz || hz > hiHz) continue;
        out.push_back({ hz, std::exp(lb - 0.25f * (la - lc) * d) });
    }
}

} // namespace

int resampledLength(int n, float sr) {
    if (std::fabs(sr - kTempoKeyRate) < 0.5f) return n;
    return std::max(0, (int)std::floor(n * (double)kTempoKeyRate / sr));
}

void resample(const float* x, int n, float sr, float* y) {
    if (std::fabs(sr - kTempoKeyRate) < 0.5f) { std::copy(x, x + n, y); return; }
    // The ratio in double: in float, 11025/48000 drifts a tenth of a sample over three minutes.
    const double ratio = (double)kTempoKeyRate / sr;
    const int m = resampledLength(n, sr);
    const double cut = std::min(1.0, ratio) * 0.95;
    const int span = (int)std::ceil(12.0 / cut);

    // Blackman-windowed sinc, tabulated at 512 points per input sample.
    constexpr int kRes = 512;
    std::vector<float> table(span * kRes + 2);
    for (int i = 0; i < (int)table.size(); ++i) {
        const double d = (double)i / kRes, a = d * cut, u = std::min(1.0, d / span);
        table[i] = (float)((a == 0 ? 1.0 : std::sin(kPi * a) / (kPi * a))
                         * (0.42 + 0.5 * std::cos(kPi * u) + 0.08 * std::cos(2 * kPi * u)));
    }
    for (int j = 0; j < m; ++j) {
        const double t = j / ratio;
        const int i0 = (int)std::floor(t);
        double acc = 0, sum = 0;
        for (int k = std::max(0, i0 - span + 1); k <= std::min(n - 1, i0 + span); ++k) {
            const double pos = std::fabs(t - k) * kRes;
            const int idx = (int)pos;
            const float f = (float)(pos - idx);
            const float h = table[idx] + (table[idx + 1] - table[idx]) * f;
            acc += x[k] * h;
            sum += h;
        }
        y[j] = sum != 0 ? (float)(acc / sum) : 0.f;
    }
}

KeyResult detectKey(const float* x, int n, const TempoKeyParams& p) {
    KeyResult r;
    const int N = std::min(p.keyFrame, Spectrum::kMaxSize), hop = std::max(1, p.keyHop);
    if (n < N) return r;
    auto sp = std::make_unique<Spectrum>();
    std::vector<Peak> frame, all;
    std::vector<int> start;

    // Pass 1: every frame's peaks, and the tuning they share. A circular mean, so a
    // peak 0.45 semitone sharp and one 0.45 flat do not cancel to zero.
    double tr = 0, ti = 0;
    for (int at = 0; at + N <= n; at += hop) {
        sp->compute(x + at, N);
        findPeaks(*sp, N, kTempoKeyRate, p.minHz, p.maxHz, p.peakFloorDb, frame);
        start.push_back((int)all.size());
        for (const Peak& q : frame) {
            const double semis = 12.0 * std::log2(q.hz / 440.0);
            const double ang = 2 * kPi * (semis - std::floor(semis));
            tr += q.amp * std::cos(ang);
            ti += q.amp * std::sin(ang);
            all.push_back(q);
        }
    }
    start.push_back((int)all.size());
    const double tune = p.estimateTuning && (tr != 0 || ti != 0) ? std::atan2(ti, tr) / (2 * kPi) : 0.0;
    r.tuningCents = (float)(tune * 100);
    const double ref = 440.0 * std::pow(2.0, tune / 12.0);

    // Pass 2: pitch classes. Each peak counts as itself and as the fundamental it
    // would be the 2nd..Hth harmonic of, weighted by cos² of its distance from the
    // semitone. Frames are normalised and log-compressed so one loud bar cannot
    // outvote ten quiet ones.
    double treble[12] = {}, bass[12] = {};
    for (size_t f = 0; f + 1 < start.size(); ++f) {
        float c[12] = {}, b[12] = {};
        for (int i = start[f]; i < start[f + 1]; ++i) {
            const Peak& q = all[i];
            float w = 1.f;
            for (int h = 1; h <= p.harmonics; ++h, w *= p.harmDecay) {
                const double f0 = q.hz / h;
                if (f0 < p.minHz) break;
                const double pitch = 12.0 * std::log2(f0 / ref) + 69.0;
                const double near = std::round(pitch), d = pitch - near;
                const float g = (float)std::pow(std::cos(kPi * d), 2.0) * w * q.amp;
                const int pc = (((int)near % 12) + 12) % 12;
                c[pc] += g;
                if (h == 1 && q.hz <= p.bassMaxHz) b[pc] += g;
            }
        }
        const float cm = *std::max_element(c, c + 12), bm = *std::max_element(b, b + 12);
        for (int i = 0; i < 12; ++i) {
            if (cm > 0) treble[i] += std::log1p(p.chromaGamma * c[i] / cm);
            if (bm > 0) bass[i] += std::log1p(p.chromaGamma * b[i] / bm);
        }
    }
    float tc[12], bc[12];
    for (int i = 0; i < 12; ++i) { tc[i] = (float)treble[i]; bc[i] = (float)bass[i]; }
    const float tmax = *std::max_element(tc, tc + 12), bmax = *std::max_element(bc, bc + 12);
    if (tmax <= 0) return r;
    for (int i = 0; i < 12; ++i) {
        r.chroma[i] = tc[i] / tmax;
        r.bassChroma[i] = bmax > 0 ? bc[i] / bmax : 0.f;
    }

    float score[24];
    std::vector<float> spec;
    const int frames = kKeyNetTrained && p.keyNet ? keySpectrogram(x, n, r.tuningCents, spec) : 0;
    if (frames < 1 || !keyNet(spec.data(), frames, score)) {
        const float* w = p.keyWeights ? p.keyWeights : kTrainedWeights;
        for (int s = 0; s < 2; ++s)
            for (int t = 0; t < 12; ++t)
                score[12 * s + t] = unitDot(tc, t, w + 12 * s) + unitDot(bc, t, w + 24 + 12 * s) + (s ? p.minorBias : 0.f);
    }
    const int best = (int)(std::max_element(score, score + 24) - score);
    double z = 0;
    for (float s : score) z += std::exp((double)s - score[best]);
    r.key = best % 12;
    r.scale = best / 12;
    r.strength = (float)(1.0 / z);
    return r;
}

TempoResult detectTempo(const float* x, int n, const TempoKeyParams& p) {
    TempoResult r;
    const int N = std::min(p.onsetFrame, Spectrum::kMaxSize), hop = std::max(1, p.onsetHop);
    const float fps = kTempoKeyRate / hop;
    if (n < N + hop * 64) return r;

    // Log-spaced bands from 40 Hz to 5 kHz, at least one bin each.
    const float binHz = kTempoKeyRate / N;
    std::vector<int> edge;
    for (int b = 0; b <= p.bands; ++b) {
        const int k = (int)std::round(40.f * std::pow(5000.f / 40.f, (float)b / p.bands) / binHz);
        if (edge.empty() || k > edge.back()) edge.push_back(std::min(k, N / 2));
    }
    const int B = (int)edge.size() - 1;
    if (B < 1) return r;

    // Onset strength: the summed rise of every band. Log first, so a hi-hat's rise
    // counts next to a kick's.
    auto sp = std::make_unique<Spectrum>();
    std::vector<float> prev(B), cur(B), oss;
    oss.reserve((n - N) / hop + 1);
    for (int at = 0; at + N <= n; at += hop) {
        sp->compute(x + at, N);
        float flux = 0.f;
        for (int b = 0; b < B; ++b) {
            float e = 0.f;
            for (int k = edge[b]; k < edge[b + 1]; ++k) e += sp->mag[k];
            cur[b] = std::log1p(p.fluxGamma * e);
            if (!oss.empty()) flux += std::max(0.f, cur[b] - prev[b]);
        }
        oss.push_back(flux);
        prev = cur;
    }

    // Remove the half-second trend, keep what rises above it.
    const int T = (int)oss.size(), W = std::max(1, (int)(fps * 0.25f));
    std::vector<double> run(T + 1, 0.0);
    for (int t = 0; t < T; ++t) run[t + 1] = run[t] + oss[t];
    std::vector<float> o(T);
    for (int t = 0; t < T; ++t) {
        const int a = std::max(0, t - W), b = std::min(T, t + W + 1);
        o[t] = std::max(0.f, oss[t] - (float)((run[b] - run[a]) / (b - a)));
    }

    const float tauMin = fps * 60.f / p.maxBpm, tauMax = fps * 60.f / p.minBpm;
    const int K = std::max(1, p.pulses);
    const int maxLag = std::min(T - 1, (int)std::ceil(2 * tauMax * K) + 2);
    if (maxLag < (int)tauMax + 2) return r;
    std::vector<float> ac(maxLag + 1);
    for (int l = 0; l <= maxLag; ++l) {
        double s = 0;
        for (int t = l; t < T; ++t) s += (double)o[t] * o[t - l];
        ac[l] = (float)(s / (T - l));
    }
    auto acAt = [&](double lag) {
        const int i = (int)std::floor(lag);
        if (i < 0 || i + 1 > maxLag) return 0.f;
        const float f = (float)(lag - i);
        return ac[i] * (1 - f) + ac[i + 1] * f;
    };
    auto train = [&](double tau, int k) {
        double s = 0;
        for (int m = 1; m <= k; ++m) s += acAt(m * tau);
        return s / k;
    };
    auto scoreAt = [&](double tau) {
        const double oct = std::log2(60.0 * fps / tau / p.priorBpm) / std::max(0.05f, p.priorOctaves);
        return train(tau, K) * std::exp(-0.5 * oct * oct);
    };

    double bestScore = -1, bestTau = 0;
    for (double tau = tauMin; tau <= tauMax; tau += 0.1) {
        const double s = scoreAt(tau);
        if (s > bestScore) { bestScore = s; bestTau = tau; }
    }
    if (bestScore <= 0) return r;

    // At the 8th multiple, one frame of lag error is an eighth of a frame in the period.
    double fine = bestTau, fineScore = -1;
    for (double tau = bestTau - 0.3; tau <= bestTau + 0.3; tau += 0.005) {
        const double s = train(tau, 8);
        if (s > fineScore) { fineScore = s; fine = tau; }
    }
    r.bpm = (float)(60.0 * fps / fine);

    double rival = 0;
    for (double m : { 2.0, 0.5, 1.5, 2.0 / 3.0 }) {
        const double c = bestTau * m;
        for (double tau = c * 0.98; tau <= c * 1.02; tau += 0.1) rival = std::max(rival, scoreAt(tau));
    }
    r.confidence = (float)(bestScore / (bestScore + rival));

    // The pulse train says how fast the period repeats, not which level a listener counts: the
    // network picks among the estimate's metrical relatives and the estimate keeps its precision.
    float probs[kTempoBins], lowAc[kTempoLowLags];
    if (p.tempoNet && tempoNet(x, n, probs, lowAc)) {
        const auto lows = [&](double bpm) {
            const int lag = std::min((int)(60.0 * kTempoKeyRate / kTempoHopSize / bpm), kTempoLowLags - 2);
            return std::max(lowAc[lag], lowAc[lag + 1]);
        };
        const double mult[] = { 1.0, 0.5, 2.0 / 3.0, 0.75, 4.0 / 3.0, 1.5, 2.0 };
        float mass[7], top = -1.f;
        int pick = 0;
        for (int i = 0; i < 7; ++i) {
            const double bpm = r.bpm * mult[i];
            mass[i] = tempoMass(probs, (float)bpm);
            if (i != 0 && (bpm < p.minBpm || bpm > p.maxBpm)) continue;
            // Double time needs low onsets at the faster rate too: a kick on each slow beat with a
            // hat between has none.
            if (mult[i] == 2.0 && lows(bpm) < 0.05f * std::max(lows(r.bpm), 0.f)) continue;
            const float v = mass[i] * (i == 0 ? p.stayBias : 1.f);
            if (v > top) { top = v; pick = i; }
        }
        float other = 0.f;
        for (int i = 0; i < 7; ++i) if (i != pick) other = std::max(other, mass[i]);
        r.confidence = mass[pick] + other > 0 ? mass[pick] / (mass[pick] + other) : 0.5f;
        if (pick != 0) {
            const double tau0 = fine / mult[pick];
            double best = -1, at = tau0;
            for (double tau = tau0 * 0.985; tau <= tau0 * 1.015; tau += 0.005) {
                const double s = train(tau, std::max(1, std::min(8, (int)((maxLag - 1) / tau))));
                if (s > best) { best = s; at = tau; }
            }
            r.bpm = (float)(60.0 * fps / at);
        }
    }
    return r;
}

} // namespace ssa
