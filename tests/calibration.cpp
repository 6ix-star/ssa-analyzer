// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Every measurement against an answer known in advance: EBU Tech 3341/3342 for
// loudness, a sine between its samples for true peak, and signals whose tempo, key,
// spectrum, onsets and dynamics follow from how they were built.
#include "sixstaraudio/analyzer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <random>
#include <vector>

using namespace sixstaraudio;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr float kSr = 44100.f;
int passed = 0, failed = 0;

void check(const char* what, double got, double want, double tol) {
    const bool ok = std::fabs(got - want) <= tol;
    std::printf("  %s  %-56s %10.4f  (want %.4f ± %.4f)\n", ok ? "PASS" : "FAIL", what, got, want, tol);
    (ok ? passed : failed)++;
}

using Signal = std::vector<float>;

Signal sine(double f, double dbfs, double sec, double phase = 0) {
    Signal x((size_t)(sec * kSr));
    const double a = std::pow(10.0, dbfs / 20.0);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float)(a * std::sin(2 * kPi * f * i / kSr + phase));
    return x;
}

Signal noise(double sigma, double sec, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> g(0.f, (float)sigma);
    Signal x((size_t)(sec * kSr));
    for (auto& v : x) v = g(rng);
    return x;
}

Signal concat(std::initializer_list<Signal> parts) {
    Signal out;
    for (const auto& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}

double midiHz(int m) { return 440.0 * std::pow(2.0, (m - 69) / 12.0); }

double lufs(const Signal& x) { return integratedLoudness(x.data(), x.data(), (int)x.size(), kSr); }
double lra(const Signal& x) { return loudnessRange(x.data(), x.data(), (int)x.size(), kSr); }
double db(double v) { return 20 * std::log10(v); }

// Kick on every beat, hat on the off-beats.
Signal drumLoop(double bpm, double sec) {
    Signal x((size_t)(sec * kSr), 0.f);
    std::mt19937 rng(5);
    std::uniform_real_distribution<float> u(-1.f, 1.f);
    const double beat = 60.0 / bpm * kSr;
    for (double at = 0; at < x.size(); at += beat / 2) {
        const bool kick = std::fmod(at, beat) < 1;
        const int len = kick ? 8000 : 2000;
        for (int k = 0; k < len && at + k < x.size(); ++k) {
            const double t = k / kSr;
            x[(size_t)at + k] += kick ? (float)(0.8 * std::exp(-t * 18) * std::sin(2 * kPi * (50 + 90 * std::exp(-t * 40)) * t))
                                      : 0.25f * (float)std::exp(-t * 90) * u(rng);
        }
    }
    return x;
}

// Chords with a few harmonics each, two seconds apiece.
Signal progression(std::initializer_list<std::initializer_list<int>> chords) {
    Signal x;
    for (const auto& chord : chords) {
        Signal c((size_t)(2 * kSr), 0.f);
        for (int m : chord)
            for (int h = 1; h <= 4; ++h)
                for (size_t i = 0; i < c.size(); ++i)
                    c[i] += (float)(0.08 / h * std::sin(2 * kPi * midiHz(m) * h * i / kSr));
        x.insert(x.end(), c.begin(), c.end());
    }
    return x;
}

} // namespace

int main() {
    std::puts("-- integrated loudness, EBU Tech 3341 --");
    check("1 kHz at -23 dBFS, both channels: -23 LUFS", lufs(sine(1000, -23, 20)), -23.0, 0.1);
    check("1 kHz at -33 dBFS, both channels: -33 LUFS", lufs(sine(1000, -33, 20)), -33.0, 0.1);
    check("-36/-23/-36 dBFS for 10/60/10 s: relative gate", lufs(concat({ sine(1000, -36, 10), sine(1000, -23, 60), sine(1000, -36, 10) })), -23.0, 0.1);
    check("-72/-36/-72 dBFS: absolute gate", lufs(concat({ sine(1000, -72, 10), sine(1000, -36, 60), sine(1000, -72, 10) })), -36.0, 0.1);
    {
        const Signal m = sine(1000, -23, 20);
        check("the same tone as a mono source: -26.01 LUFS", integratedLoudness(m.data(), nullptr, (int)m.size(), kSr), -26.01, 0.1);
    }

    std::puts("-- loudness range, EBU Tech 3342 --");
    check("case 1: -20 then -30 dBFS", lra(concat({ sine(1000, -20, 20), sine(1000, -30, 20) })), 10.0, 1.0);
    check("case 2: -20 then -15 dBFS", lra(concat({ sine(1000, -20, 20), sine(1000, -15, 20) })), 5.0, 1.0);
    check("case 3: -40 then -20 dBFS", lra(concat({ sine(1000, -40, 20), sine(1000, -20, 20) })), 20.0, 1.0);
    check("case 4: -50/-35/-20/-35/-50 dBFS", lra(concat({ sine(1000, -50, 20), sine(1000, -35, 20), sine(1000, -20, 20), sine(1000, -35, 20), sine(1000, -50, 20) })), 15.0, 1.0);

    std::puts("-- true peak --");
    {
        // fs/4 sampled 45 degrees off its crests: every sample reads 0.707, the wave reaches 1.0.
        const Signal x = sine(kSr / 4, 0, 1, kPi / 4);
        double sp = 0;
        for (float v : x) sp = std::max(sp, (double)std::fabs(v));
        check("fs/4 sine, sample peak", db(sp), -3.01, 0.02);
        check("fs/4 sine, true peak", db(truePeak(x.data(), (int)x.size())), 0.0, 0.3);
        const Signal y = sine(997, -6, 2);
        check("997 Hz at -6 dBFS, true peak", db(truePeak(y.data(), (int)y.size())), -6.0, 0.05);
    }

    std::puts("-- spectral shape --");
    {
        const Signal x = sine(1000, -10, 5);
        const SpectralShape s = spectralShape(x.data(), (int)x.size(), kSr);
        check("1 kHz sine, centroid", s.centroidHz, 1000.0, 15.0);
        check("1 kHz sine, rolloff", s.rolloffHz, 1000.0, 15.0);
        check("a steady sine has no flux", s.flux, 0.0, 0.002);
        const Signal w = noise(0.1, 5, 7);
        const SpectralShape t = spectralShape(w.data(), (int)w.size(), kSr);
        check("white noise, centroid at half Nyquist", t.centroidHz, kSr / 4, 200.0);
        check("white noise, rolloff at 85% of Nyquist", t.rolloffHz, 0.85 * kSr / 2, 200.0);
        check("white noise, contrast: Rayleigh's 14.3 dB", t.contrastDb, 14.3, 1.0);
    }

    std::puts("-- chroma --");
    {
        int right = 0;
        for (int m = 36; m <= 72; ++m) {
            const Signal x = sine(midiHz(m), -12, 2);
            const SpectralShape s = spectralShape(x.data(), (int)x.size(), kSr);
            right += (int)(std::max_element(s.chroma, s.chroma + 12) - s.chroma) == m % 12;
        }
        check("37 semitones C2..C5, each in its own class", right, 37, 0);
        Signal chord((size_t)(4 * kSr), 0.f);
        for (int m : { 48, 52, 55, 60, 64, 67, 72 }) {
            const Signal t = sine(midiHz(m), -24, 4);
            for (size_t i = 0; i < chord.size(); ++i) chord[i] += t[i];
        }
        check("C major triad: tonal clarity near 1", spectralShape(chord.data(), (int)chord.size(), kSr).clarity, 1.0, 0.1);
        const Signal w = noise(0.1, 5, 3);
        check("white noise: tonal clarity near 0", spectralShape(w.data(), (int)w.size(), kSr).clarity, 0.0, 0.15);
    }

    std::puts("-- onsets --");
    for (double rate : { 2.0, 4.0, 8.0 }) {
        Signal x = noise(0.001, 10, 11);
        const int step = (int)(kSr / rate);
        for (size_t at = step / 2; at + 400 < x.size(); at += step)
            for (int k = 0; k < 400; ++k) x[at + k] += (float)(0.5 * std::exp(-k / 60.0) * std::sin(k * 0.9));
        char label[64];
        std::snprintf(label, sizeof label, "%.0f clicks per second", rate);
        check(label, attackDensity(x.data(), (int)x.size(), kSr), rate, rate * 0.1);
    }

    std::puts("-- zero crossings and dynamics --");
    {
        const Signal x = sine(441, -6, 2, 0.3);
        check("441 Hz sine crosses 882 times a second", zeroCrossingRate(x.data(), (int)x.size()), 882.0 / kSr, 0.0005);
        const Signal flat = sine(1000, -12, 20);
        check("a steady tone has no dynamic complexity", dynamicComplexity(flat.data(), (int)flat.size(), kSr), 0.0, 0.05);
        const Signal q = concat({ sine(1000, -10, 15), sine(1000, -20, 5) });
        check("15 s at -10 then 5 s at -20 dBFS (Essentia: 3.02)", dynamicComplexity(q.data(), (int)q.size(), kSr), 3.02, 0.1);
        const Signal lo = concat({ sine(100, -10, 10), sine(1000, -10, 10) });
        check("100 Hz then 1 kHz at equal level (Essentia: 3.45)", dynamicComplexity(lo.data(), (int)lo.size(), kSr), 3.45, 0.1);
    }

    std::puts("-- tempo and key --");
    for (double bpm : { 85.0, 128.0, 140.0 }) {
        const Signal x = drumLoop(bpm, 30);
        const Features f = analyze(x.data(), nullptr, (int)x.size(), kSr);
        char label[64];
        std::snprintf(label, sizeof label, "drum loop at %.0f BPM", bpm);
        check(label, f.bpm, bpm, 0.5);
    }
    {
        // i - iv - V - i in A minor, then I - IV - V - I in E flat major.
        const Signal am = progression({ { 57, 60, 64 }, { 50, 53, 57 }, { 52, 56, 59 }, { 57, 60, 64 } });
        const Features a = analyze(am.data(), nullptr, (int)am.size(), kSr);
        check("A minor progression: key A (9)", a.key, 9, 0);
        check("A minor progression: minor", a.scale, 1, 0);
        const Signal eb = progression({ { 51, 55, 58 }, { 56, 60, 63 }, { 58, 62, 65 }, { 51, 55, 58 } });
        const Features e = analyze(eb.data(), nullptr, (int)eb.size(), kSr);
        check("E flat major progression: key Eb (3)", e.key, 3, 0);
        check("E flat major progression: major", e.scale, 0, 0);
        Signal detuned((size_t)(2 * kSr), 0.f);
        for (int m : { 57, 60, 64 })
            for (size_t i = 0; i < detuned.size(); ++i)
                detuned[i] += (float)(0.1 * std::sin(2 * kPi * midiHz(m) * std::pow(2.0, 0.3 / 12) * i / kSr));
        const Features d = analyze(detuned.data(), nullptr, (int)detuned.size(), kSr);
        check("A minor triad tuned 30 cents sharp: tuning", d.tuningCents, 30.0, 3.0);
    }

    std::printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
