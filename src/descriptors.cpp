// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Spectral shape, chroma, onsets, zero crossings and dynamic complexity.
#include "ssa/analyzer.h"
#include "spectrum.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace ssa {

namespace {

constexpr int kFrame = 4096, kHop = 2048;
constexpr double kLoudFrame = 0.001;   // mean square of -30 dBFS

// Jiang et al. 2002: per octave band, the mean of the top 20% of bins over the mean of
// the bottom 20%, in dB, averaged over bands. Bands reach 16 kHz rather than 8.
double contrastDb(const float* mag, int bins, double df) {
    static const double edges[] = { 0, 100, 200, 400, 800, 1600, 3200, 8000, 16000 };
    double sum = 0;
    int used = 0;
    std::vector<float> band;
    for (int b = 0; b + 1 < (int)(sizeof edges / sizeof *edges); ++b) {
        const int lo = std::max(0, (int)std::ceil(edges[b] / df));
        const int hi = std::min(bins - 1, (int)std::floor(edges[b + 1] / df));
        if (hi - lo + 1 < 5) continue;
        band.assign(mag + lo, mag + hi + 1);
        std::sort(band.begin(), band.end());
        const int k = std::max(1, (int)std::lround(0.2 * band.size()));
        double valley = 0, peak = 0;
        for (int i = 0; i < k; ++i) { valley += band[i]; peak += band[band.size() - 1 - i]; }
        sum += 20.0 * std::log10((peak / k + 1e-10) / (valley / k + 1e-10));
        ++used;
    }
    return used ? sum / used : 0.0;
}

// Harmonic pitch-class profile after Gómez 2006: peaks from 25 Hz to 3.5 kHz, whitened
// against a smooth spectral envelope, folded onto twelve classes with a cosine window
// one semitone wide. A peak also votes for the fundamentals it could be a harmonic of:
// harmonics 1, 2 and 4 fold onto its own class, the 3rd a fifth below, the 5th a major
// third below.
constexpr double kC4 = 261.6255653005986;
constexpr int kMaxPeaks = 60;
struct Fold { double semis, weight; };
const Fold kFolds[] = { { 0.0, 9.0 }, { 7.019550008653874, 1.0 }, { 3.863137138648348, 0.7419 } };

struct Point { double f, v; };

void chromaFrame(const float* mag, int bins, double df, std::vector<Point>& peaks, std::vector<Point>& env, double* out) {
    peaks.clear();
    const int lo = std::max(1, (int)std::ceil(25.0 / df));
    const int hi = std::min(bins - 2, (int)std::floor(3500.0 / df));
    for (int k = lo; k <= hi; ++k) {
        const float m = mag[k];
        if (m <= 1e-4f || m <= mag[k - 1] || m < mag[k + 1]) continue;
        const double a = 20 * std::log10(mag[k - 1] + 1e-12), b = 20 * std::log10(m + 1e-12),
                     c = 20 * std::log10(mag[k + 1] + 1e-12);
        const double den = a - 2 * b + c;
        const double p = std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
        peaks.push_back({ (k + p) * df, std::pow(10.0, (b - 0.25 * (a - c) * p) / 20.0) });
    }
    if (peaks.empty()) return;
    if ((int)peaks.size() > kMaxPeaks) {
        std::nth_element(peaks.begin(), peaks.begin() + kMaxPeaks, peaks.end(),
                         [](const Point& x, const Point& y) { return x.v > y.v; });
        peaks.resize(kMaxPeaks);
    }

    // Envelope every 100 Hz to 4.2 kHz: an energy-weighted mean over 0.66f..1.58f with a
    // fourth-power triangle, so it rides on the partials rather than the gaps between them.
    constexpr double kStep = 100.0;
    env.clear();
    for (double fr = 0; fr <= 4200.0; fr += kStep) {
        const int l = std::min(bins - 1, (int)(std::max(0.0, fr - std::max(50.0, 0.34 * fr)) / df + 0.5));
        const int h = std::max(l + 1, std::min(bins, (int)((fr + std::max(50.0, 0.58 * fr)) / df + 0.5)));
        const double c = 0.5 * (l + h), half = h - c;
        double num = 0, den = 0;
        for (int k = l; k < h; ++k) {
            double w = 1.0 - std::fabs(k - c) / half;
            w *= w;
            w *= w;
            const double e2 = (double)mag[k] * mag[k];
            num += e2 * w * e2;
            den += w * e2;
        }
        env.push_back({ fr, 10 * std::log10((den > 0 ? num / den : 0) + 1e-24) });
    }
    for (const Point& pk : peaks) {
        const int j = std::min((int)env.size() - 2, (int)(pk.f / kStep));
        const double e = env[j].v + (pk.f - env[j].f) / kStep * (env[j + 1].v - env[j].v);
        // Capped at the envelope, tilted -5 dB/kHz so the bass that carries the root
        // outweighs the hats; 30 dB under the envelope is noise.
        double rdb = 20 * std::log10(pk.v + 1e-12) - e;
        if (rdb < -30) continue;
        rdb = std::min(rdb, 0.0) - 5.0 * pk.f / 1000.0;
        const double w2 = std::pow(10.0, rdb / 10.0);
        for (const Fold& fd : kFolds) {
            double pc = std::fmod(12.0 * std::log2(pk.f / kC4) - fd.semis, 12.0);
            if (pc < 0) pc += 12.0;
            for (int cls = 0; cls < 12; ++cls) {
                double d = pc - cls;
                if (d >= 6) d -= 12; else if (d < -6) d += 12;
                if (std::fabs(d) > 0.5) continue;
                out[cls] += fd.weight * std::cos(kPi * d) * w2;
            }
        }
    }
}

} // namespace

SpectralShape spectralShape(const float* x, int n, float sr) {
    SpectralShape s;
    auto sp = std::make_unique<Spectrum>();
    const int bins = kFrame / 2 + 1;
    const double df = (double)sr / kFrame;
    std::vector<double> prev(bins, 0.0), cur(bins);
    std::vector<Point> peaks, env;
    double sumC = 0, sumR = 0, sumK = 0, flux = 0, chroma[12] = {};
    int fluxN = 0, chromaN = 0;

    for (int i = 0; i + kFrame < n; i += kHop) {
        double e = 0;
        for (int k = 0; k < kFrame; ++k) e += (double)x[i + k] * x[i + k];
        e /= kFrame;
        sp->compute(x + i, kFrame);
        const float* m = sp->mag;

        double tot = 0, energy = 0, num = 0;
        for (int b = 0; b < bins; ++b) { tot += m[b]; energy += (double)m[b] * m[b]; num += (double)b * m[b]; }
        // Flux compares shapes, not levels: the same track mixed quieter scores the same.
        for (int b = 0; b < bins; ++b) cur[b] = tot > 1e-12 ? m[b] / tot : 0.0;
        if (i > 0) {
            double d = 0;
            for (int b = 0; b < bins; ++b) { const double t = cur[b] - prev[b]; d += t * t; }
            flux += std::sqrt(d);
            ++fluxN;
        }
        std::swap(prev, cur);

        // Silence between sections must not drag the shape down.
        if (e < kLoudFrame) continue;
        sumC += tot > 1e-12 ? num / tot * df : 0.0;
        double acc = 0;
        int roll = bins - 1;
        for (int b = 0; b < bins; ++b) {
            acc += (double)m[b] * m[b];
            if (acc >= 0.85 * energy) { roll = b; break; }
        }
        sumR += roll * df;
        sumK += contrastDb(m, bins, df);

        double frame[12] = {};
        chromaFrame(m, bins, df, peaks, env, frame);
        double fs = 0;
        for (double v : frame) fs += v;
        if (fs > 1e-12) {
            for (int c = 0; c < 12; ++c) chroma[c] += frame[c] / fs;
            ++chromaN;
        }
        ++s.frames;
    }

    if (s.frames) {
        s.centroidHz = sumC / s.frames;
        s.rolloffHz = sumR / s.frames;
        s.contrastDb = sumK / s.frames;
    }
    s.flux = fluxN ? flux / fluxN : 0.0;
    if (chromaN) {
        for (int c = 0; c < 12; ++c) s.chroma[c] = chroma[c] / chromaN;
        double sorted[12];
        std::copy(s.chroma, s.chroma + 12, sorted);
        std::sort(sorted, sorted + 12, [](double a, double b) { return a > b; });
        double top7 = 0, all = 0;
        for (int c = 0; c < 12; ++c) { all += sorted[c]; if (c < 7) top7 += sorted[c]; }
        // A flat profile puts 7/12 in its top seven classes, a purely diatonic one all of it.
        if (all > 1e-12) s.clarity = std::min(1.0, std::max(0.0, (top7 / all - 7.0 / 12.0) / (5.0 / 12.0)));
    }
    return s;
}

// High-frequency content plus complex-domain deviation (Bello et al. 2005), each
// scaled to its maximum, smoothed over five hops and picked over a median threshold
// (Brossier 2006): an onset is where the curve stays above it for two hops or more.
double attackDensity(const float* x, int n, float sr) {
    constexpr int N = 1024, H = 512, kBins = N / 2 + 1, W = 5;
    constexpr double kSilence = 0.02, kAlpha = 0.1;
    if (n < 4 * N) return 0.0;
    auto sp = std::make_unique<Spectrum>();
    const int frames = (n - N) / H + 1;
    std::vector<double> hfc(frames, 0.0), cd(frames, 0.0);
    // Phases as unit phasors (a silent bin has phase 0): the predicted phase 2*p1 - p2 and its
    // cosine against the current phase come from complex products, with no atan2 or cos per bin.
    std::vector<float> m1(kBins, 0.f), u1r(kBins, 1.f), u1i(kBins, 0.f), u2r(kBins, 1.f), u2i(kBins, 0.f);

    for (int f = 0; f < frames; ++f) {
        sp->compute(x + (size_t)f * H, N);
        double h = 0, c = 0;
        for (int b = 0; b < kBins; ++b) {
            const double m = sp->mag[b];
            const double xr = sp->re[b], xi = sp->im[b], r = std::sqrt(xr * xr + xi * xi);
            const double ur = r > 0 ? xr / r : 1.0, ui = r > 0 ? xi / r : 0.0;
            h += b * m;
            // Distance from where a steady partial would be now, in magnitude and phase:
            // cos(p - (2*p1 - p2)) = Re(u * conj(u1)^2 * u2).
            const double ar = (double)u1r[b] * u1r[b] - (double)u1i[b] * u1i[b], ai = -2.0 * u1r[b] * u1i[b];
            const double br = ar * u2r[b] - ai * u2i[b], bi = ar * u2i[b] + ai * u2r[b];
            const double cosd = ur * br - ui * bi;
            c += std::sqrt(std::max(0.0, m1[b] * m1[b] + m * m - 2.0 * m1[b] * m * cosd));
            u2r[b] = u1r[b];
            u2i[b] = u1i[b];
            u1r[b] = (float)ur;
            u1i[b] = (float)ui;
            m1[b] = (float)m;
        }
        hfc[f] = h;
        cd[f] = c;
    }
    const double hm = *std::max_element(hfc.begin(), hfc.end());
    const double cm = *std::max_element(cd.begin(), cd.end());
    if (hm <= 0 || cm <= 0) return 0.0;

    std::vector<double> d(frames), ma(frames);
    for (int f = 0; f < frames; ++f) d[f] = hfc[f] / hm + cd[f] / cm;
    double run = 0;
    for (int f = 0; f < frames; ++f) {
        run += d[f] - (f >= W ? d[f - W] : 0.0);
        ma[f] = run / W < 2 * kSilence ? 0.0 : run / W;
    }
    std::vector<char> over(frames, 0);
    for (int f = 1; f < frames; ++f) {
        double w[W], mean = 0;
        for (int k = 0; k < W; ++k) { w[k] = f - k >= 1 ? ma[f - k] : 0.0; mean += w[k]; }
        std::nth_element(w, w + W / 2, w + W);
        over[f] = ma[f] > w[W / 2] + kAlpha * mean / W;
    }
    int count = 0;
    for (int f = 0; f + 1 < frames; ++f) count += over[f] && !(f > 0 && over[f - 1]) && over[f + 1];
    return count / ((double)n / sr);
}

double zeroCrossingRate(const float* x, int n) {
    if (n < 2) return 0.0;
    int c = 0;
    for (int i = 1; i < n; ++i) c += (x[i] < 0) != (x[i - 1] < 0);
    return (double)c / n;
}

// Streich 2007: Vickers' loudness (a first-order high-pass at 201 Hz) through a 35 ms
// leaky integrator, read every 200 ms; the mean absolute deviation from an overall level
// that leans towards the loud frames.
double dynamicComplexity(const float* x, int n, float sr) {
    const double k = std::tan(kPi * 201.0 / sr), b0 = 1.0 / (1.0 + k), a1 = (k - 1.0) / (k + 1.0);
    const double c = std::exp(-1.0 / (0.035 * sr));
    const int F = (int)std::lround(0.2 * sr);
    const int frames = F > 0 ? n / F : 0;
    std::vector<double> lv;
    lv.reserve(frames);
    double xp = 0, yp = 0, v = 0;
    for (int f = 0; f < frames; ++f) {
        for (int i = 0; i < F; ++i) {
            const double xi = x[(size_t)f * F + i];
            const double y = b0 * (xi - xp) - a1 * yp;
            xp = xi;
            yp = y;
            v = c * v + (1.0 - c) * y * y;
        }
        lv.push_back(std::max(-100.0, 10.0 * std::log10(v + 1e-30)));
    }
    size_t a = 0, b = lv.size();
    while (a < b && lv[a] <= -100.0) ++a;
    while (b > a && lv[b - 1] <= -100.0) --b;
    if (b - a < 2) return 0.0;

    double ws = 0, wl = 0;
    for (size_t i = a; i < b; ++i) {
        const double w = std::pow(0.9, -lv[i]);
        ws += w;
        wl += w * lv[i];
    }
    const double level = wl / ws;
    double dev = 0;
    for (size_t i = a; i < b; ++i) dev += std::fabs(lv[i] - level);
    return dev / (b - a);
}

} // namespace ssa
