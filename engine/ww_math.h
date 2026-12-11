/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Small float maths for the control rate (once a block), so the engine needs no libm on the FM-1.
 * Accuracy (tests/host_test.c checks it against libm): exp2 within 1e-6 relative over -30..30,
 * log2 within 3e-7 absolute. The audio path itself is integer. */
#ifndef WW_MATH_H
#define WW_MATH_H
#include <stdint.h>

static inline float ww_exp2(float x)
{
    if (x < -126.f) return 0.f;
    if (x > 127.f) x = 127.f;
    float fl = (float)(int32_t)(x < 0 ? x - 0.5f : x + 0.5f);   /* nearest integer: f in -0.5..0.5 */
    const float f = x - fl;
    /* 2^f = e^(f ln2): Taylor to degree 7 on -0.5..0.5, error under 1e-8 */
    const float t = f * 0.6931471806f;
    float p = 1.f + t * (1.f + t * (0.5f + t * (0.1666666667f + t * (0.04166666667f + t * (0.008333333333f + t * (0.001388888889f + t * 0.0001984126984f))))));
    union { float f; int32_t i; } u = { p };
    u.i += (int32_t)fl << 23;
    return u.f;
}

static inline float ww_log2(float x)
{
    if (x <= 0.f) return -126.f;
    union { float f; int32_t i; } u = { x };
    const int32_t e = ((u.i >> 23) & 0xFF) - 127;
    u.i = (u.i & 0x007FFFFF) | 0x3F800000;               /* mantissa in 1..2 */
    float m = u.f;
    float ex = (float)e;
    if (m > 1.41421356f) { m *= 0.5f; ex += 1.f; }       /* centre on 1: m in 0.707..1.414 */
    const float t = (m - 1.f) / (m + 1.f), t2 = t * t;   /* log(m) = 2 atanh(t) */
    const float s = t * (2.f + t2 * (0.6666666667f + t2 * (0.4f + t2 * (0.2857142857f + t2 * 0.2222222222f))));
    return ex + s * 1.442695041f;
}

static inline float ww_exp(float x) { return ww_exp2(x * 1.442695041f); }
static inline float ww_pow(float b, float e) { return b <= 0.f ? 0.f : ww_exp2(e * ww_log2(b)); }
static inline float ww_mtof(float n) { return 440.f * ww_exp2((n - 69.f) * (1.f / 12.f)); }
static inline float ww_clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

/* sin and cos of x in 0..pi/2 (the pan law), within 1e-6 */
static inline float ww_sin_q(float x)
{
    const float x2 = x * x;
    return x * (1.f - x2 * (1.f / 6 - x2 * (1.f / 120 - x2 * (1.f / 5040 - x2 * (1.f / 362880 - x2 * (1.f / 39916800))))));
}
/* cos on 0..pi/2 by its own series (not sin(pi/2 - x)): exact near 0, where low filter coefficients need it */
static inline float ww_cos_q(float x)
{
    const float x2 = x * x;
    return 1.f - x2 * (.5f - x2 * (1.f / 24 - x2 * (1.f / 720 - x2 * (1.f / 40320 - x2 * (1.f / 3628800 - x2 * (1.f / 479001600))))));
}

/* sin and cos of any angle, within 1e-6 */
static inline float ww_sinf(float x)
{
    const float tp = 6.283185307f;
    x -= tp * (float)(int32_t)(x / tp);
    if (x < 0) x += tp;
    if (x <= 1.5707963f) return ww_sin_q(x);
    if (x <= 3.1415927f) return ww_sin_q(3.1415927f - x);
    if (x <= 4.712389f) return -ww_sin_q(x - 3.1415927f);
    return -ww_sin_q(6.283185307f - x);
}
static inline float ww_cosf(float x)
{
    const float tp = 6.283185307f;
    if (x < 0) x = -x;
    x -= tp * (float)(int32_t)(x / tp);
    if (x <= 1.5707963f) return ww_cos_q(x);
    if (x <= 3.1415927f) return -ww_cos_q(3.1415927f - x);
    if (x <= 4.712389f) return -ww_cos_q(x - 3.1415927f);
    return ww_cos_q(6.283185307f - x);
}
static inline float ww_db(float db) { return ww_exp2(db * 0.16609640474f); }          /* dB to gain */
static inline float ww_todb(float g) { return 6.0205999f * ww_log2(g > 1e-9f ? g : 1e-9f); }

#endif
