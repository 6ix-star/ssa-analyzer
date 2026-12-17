// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#pragma once
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#elif defined(__wasm_simd128__)
#include <wasm_simd128.h>
#endif

// Four floats at once where the machine has them (SSE2, NEON, wasm built with -msimd128), one by one elsewhere;
// no fused multiply-adds, so the numbers are the same everywhere.
namespace simd4 {
#if defined(__SSE2__) || defined(_M_X64)
typedef __m128 F4;
inline F4 load(const float* p) { return _mm_loadu_ps(p); }
inline void store(float* p, F4 a) { _mm_storeu_ps(p, a); }
inline F4 all(float x) { return _mm_set1_ps(x); }
inline F4 add(F4 a, F4 b) { return _mm_add_ps(a, b); }
inline F4 sub(F4 a, F4 b) { return _mm_sub_ps(a, b); }
inline F4 mul(F4 a, F4 b) { return _mm_mul_ps(a, b); }
inline void transpose(F4& a, F4& b, F4& c, F4& d) { _MM_TRANSPOSE4_PS(a, b, c, d); }
#elif defined(__ARM_NEON)
typedef float32x4_t F4;
inline F4 load(const float* p) { return vld1q_f32(p); }
inline void store(float* p, F4 a) { vst1q_f32(p, a); }
inline F4 all(float x) { return vdupq_n_f32(x); }
inline F4 add(F4 a, F4 b) { return vaddq_f32(a, b); }
inline F4 sub(F4 a, F4 b) { return vsubq_f32(a, b); }
inline F4 mul(F4 a, F4 b) { return vmulq_f32(a, b); }
inline void transpose(F4& a, F4& b, F4& c, F4& d) {
    const float32x4x2_t x = vzipq_f32(a, c), y = vzipq_f32(b, d);
    const float32x4x2_t l = vzipq_f32(x.val[0], y.val[0]), h = vzipq_f32(x.val[1], y.val[1]);
    a = l.val[0]; b = l.val[1]; c = h.val[0]; d = h.val[1];
}
#elif defined(__wasm_simd128__)
typedef v128_t F4;
inline F4 load(const float* p) { return wasm_v128_load(p); }
inline void store(float* p, F4 a) { wasm_v128_store(p, a); }
inline F4 all(float x) { return wasm_f32x4_splat(x); }
inline F4 add(F4 a, F4 b) { return wasm_f32x4_add(a, b); }
inline F4 sub(F4 a, F4 b) { return wasm_f32x4_sub(a, b); }
inline F4 mul(F4 a, F4 b) { return wasm_f32x4_mul(a, b); }
inline void transpose(F4& a, F4& b, F4& c, F4& d) {
    const F4 t0 = wasm_i32x4_shuffle(a, b, 0, 4, 1, 5), t1 = wasm_i32x4_shuffle(a, b, 2, 6, 3, 7);
    const F4 t2 = wasm_i32x4_shuffle(c, d, 0, 4, 1, 5), t3 = wasm_i32x4_shuffle(c, d, 2, 6, 3, 7);
    a = wasm_i32x4_shuffle(t0, t2, 0, 1, 4, 5); b = wasm_i32x4_shuffle(t0, t2, 2, 3, 6, 7);
    c = wasm_i32x4_shuffle(t1, t3, 0, 1, 4, 5); d = wasm_i32x4_shuffle(t1, t3, 2, 3, 6, 7);
}
#else
struct F4 { float v[4]; };
inline F4 load(const float* p) { return { { p[0], p[1], p[2], p[3] } }; }
inline void store(float* p, F4 a) { p[0] = a.v[0]; p[1] = a.v[1]; p[2] = a.v[2]; p[3] = a.v[3]; }
inline F4 all(float x) { return { { x, x, x, x } }; }
inline F4 add(F4 a, F4 b) { return { { a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3] } }; }
inline F4 sub(F4 a, F4 b) { return { { a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2], a.v[3] - b.v[3] } }; }
inline F4 mul(F4 a, F4 b) { return { { a.v[0] * b.v[0], a.v[1] * b.v[1], a.v[2] * b.v[2], a.v[3] * b.v[3] } }; }
inline void transpose(F4& a, F4& b, F4& c, F4& d) {
    const F4 A = a, B = b, C = c, D = d;
    a = { { A.v[0], B.v[0], C.v[0], D.v[0] } };
    b = { { A.v[1], B.v[1], C.v[1], D.v[1] } };
    c = { { A.v[2], B.v[2], C.v[2], D.v[2] } };
    d = { { A.v[3], B.v[3], C.v[3], D.v[3] } };
}
#endif

// Σ a[i]·b[i], in sixteen lanes: the same sum on every machine.
inline float dot(const float* a, const float* b, int n) {
    F4 s0 = all(0.f), s1 = s0, s2 = s0, s3 = s0;
    int i = 0;
    for (; i + 16 <= n; i += 16) {
        s0 = add(s0, mul(load(a + i), load(b + i)));
        s1 = add(s1, mul(load(a + i + 4), load(b + i + 4)));
        s2 = add(s2, mul(load(a + i + 8), load(b + i + 8)));
        s3 = add(s3, mul(load(a + i + 12), load(b + i + 12)));
    }
    for (; i + 4 <= n; i += 4) s0 = add(s0, mul(load(a + i), load(b + i)));
    float v[4];
    store(v, add(add(s0, s1), add(s2, s3)));
    float acc = (v[0] + v[1]) + (v[2] + v[3]);
    for (; i < n; ++i) acc += a[i] * b[i];
    return acc;
}
}  // namespace simd4
