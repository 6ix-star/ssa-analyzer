// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstring>
#include "simd4.h"

namespace fft4 {
using namespace simd4;
// Four radix-4 butterflies: outputs r0..r3, i0..i3 before the twiddles.
struct Four { F4 r0, i0, r1, i1, r2, i2, r3, i3; };
inline Four butterfly(const float* xr, const float* xi, int sm) {
    const F4 ar = load(xr), ai = load(xi), br = load(xr + sm), bi = load(xi + sm);
    const F4 cr = load(xr + 2 * sm), ci = load(xi + 2 * sm), dr = load(xr + 3 * sm), di = load(xi + 3 * sm);
    const F4 pr = add(ar, cr), pi = add(ai, ci), mr = sub(ar, cr), mi = sub(ai, ci);
    const F4 qr = add(br, dr), qi = add(bi, di), jr = sub(bi, di), ji = sub(dr, br);   // -j (b - d)
    return { add(pr, qr), add(pi, qi), add(mr, jr), add(mi, ji), sub(pr, qr), sub(pi, qi), sub(mr, jr), sub(mi, ji) };
}
inline void twiddle(F4& r, F4& i, F4 wr, F4 wi) {
    const F4 t = sub(mul(r, wr), mul(i, wi));
    i = add(mul(r, wi), mul(i, wr));
    r = t;
}
}  // namespace fft4

// The plugins' FFT: Stockham radix-4 (one radix-2 pass when the size asks for it) on split
// float arrays, twiddles from a table. N is a power of two, 16 ≤ N ≤ NMAX. An object is one thread's.
template <int NMAX>
struct FastFft {
    int n = 0;
    float wr[NMAX], wi[NMAX], tr[NMAX], ti[NMAX];
    float fr[3 * (NMAX / 4)], fi[3 * (NMAX / 4)];    // the first pass's twiddles, in its own order

    void init(int N) {
        if (n == N) return;
        n = N;
        for (int k = 0; k < N; ++k) {
            const double a = -6.283185307179586476925 * k / N;
            wr[k] = (float)std::cos(a);
            wi[k] = (float)std::sin(a);
        }
        for (int p = 0; p < N / 4; ++p)
            for (int j = 0; j < 3; ++j) {
                fr[j * (N / 4) + p] = wr[(j + 1) * p];
                fi[j * (N / 4) + p] = wi[(j + 1) * p];
            }
    }

    // Forward, unscaled, in place. The inverse, unscaled, is run(im, re).
    void run(float* re, float* im) {
        float *xr = re, *xi = im, *yr = tr, *yi = ti;
        int len = n, s = 1;
        for (; len >= 4; len >>= 2, s <<= 2) {
            if (s == 1) first(xr, xi, yr, yi);
            else pass4(xr, xi, yr, yi, s, len >> 2);
            float* t = xr; xr = yr; yr = t;
            t = xi; xi = yi; yi = t;
        }
        if (len == 2) {
            for (int q = 0; q < s; q += 4) {
                using namespace fft4;
                const F4 ar = load(xr + q), ai = load(xi + q), br = load(xr + q + s), bi = load(xi + q + s);
                store(yr + q, add(ar, br));
                store(yi + q, add(ai, bi));
                store(yr + q + s, sub(ar, br));
                store(yi + q + s, sub(ai, bi));
            }
            float* t = xr; xr = yr; yr = t;
            t = xi; xi = yi; yi = t;
        }
        if (xr != re) {
            std::memcpy(re, xr, sizeof(float) * (size_t)n);
            std::memcpy(im, xi, sizeof(float) * (size_t)n);
        }
    }

private:
    void first(const float* xr, const float* xi, float* yr, float* yi) const {
        using namespace fft4;
        const int m = n / 4;
        for (int p = 0; p < m; p += 4) {
            Four f = butterfly(xr + p, xi + p, m);
            twiddle(f.r1, f.i1, load(fr + p), load(fi + p));
            twiddle(f.r2, f.i2, load(fr + m + p), load(fi + m + p));
            twiddle(f.r3, f.i3, load(fr + 2 * m + p), load(fi + 2 * m + p));
            transpose(f.r0, f.r1, f.r2, f.r3);
            transpose(f.i0, f.i1, f.i2, f.i3);
            float *a = yr + 4 * p, *b = yi + 4 * p;
            store(a, f.r0); store(a + 4, f.r1); store(a + 8, f.r2); store(a + 12, f.r3);
            store(b, f.i0); store(b + 4, f.i1); store(b + 8, f.i2); store(b + 12, f.i3);
        }
    }
    void pass4(const float* xr, const float* xi, float* yr, float* yi, int s, int m) const {
        using namespace fft4;
        for (int p = 0; p < m; ++p) {
            const F4 w1r = all(wr[p * s]), w1i = all(wi[p * s]), w2r = all(wr[2 * p * s]), w2i = all(wi[2 * p * s]);
            const F4 w3r = all(wr[3 * p * s]), w3i = all(wi[3 * p * s]);
            const float *ar = xr + s * p, *ai = xi + s * p;
            float *br = yr + 4 * s * p, *bi = yi + 4 * s * p;
            for (int q = 0; q < s; q += 4) {
                Four f = butterfly(ar + q, ai + q, s * m);
                twiddle(f.r1, f.i1, w1r, w1i);
                twiddle(f.r2, f.i2, w2r, w2i);
                twiddle(f.r3, f.i3, w3r, w3i);
                store(br + q, f.r0); store(bi + q, f.i0);
                store(br + q + s, f.r1); store(bi + q + s, f.i1);
                store(br + q + 2 * s, f.r2); store(bi + q + 2 * s, f.i2);
                store(br + q + 3 * s, f.r3); store(bi + q + 3 * s, f.i3);
            }
        }
    }
};
