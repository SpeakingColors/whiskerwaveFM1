/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Port of 15 of the WhiskerWave plugin's 55 filter models (src/Filters.h, VFilt). The combs are left out:
 * each needs a 2048-sample buffer per voice and channel, which the FM-1's RAM cannot spare. */
#include "ww_filter.h"
#include "ww_engine.h"
#include "ww_math.h"

const char *const ww_filter_names[WW_NFILT] = {
    "Off", "LP 12", "LP 24", "HP 12", "HP 24", "BP 12", "Notch", "Ladder 24", "Acid 18", "Dirty 12",
    "Mono Ladder", "Raw 12", "Morph", "Vowel", "Phaser", "DJ"};
static const int PT[WW_NFILT] = {0, 2, 3, 6, 7, 8, 10, 14, 16, 19, 47, 48, 54, 55, 34, 41};
static const float FORM[5][3] = {{800, 1150, 2900}, {400, 1600, 2700}, {270, 2140, 2950}, {450, 830, 2830}, {325, 700, 2530}};

enum { GG, KFB, RES, SH, FG, MIX, DG, MK };

static float tanf_(float x)      /* tan for 0..~1.48 (the cutoff warp) */
{
    const float s = ww_sin_q(x < 1.5707f ? x : 1.5707f), c = ww_cos_q(x < 1.5707f ? x : 1.5707f);
    return s / (c > 1e-6f ? c : 1e-6f);
}
static float sin_full(float x)   /* any x, for the biquad set-up */
{
    const float tp = 6.283185307f;
    x -= tp * (float)(int)(x / tp);
    if (x < 0) x += tp;
    if (x <= 1.5707963f) return ww_sin_q(x);
    if (x <= 3.1415927f) return ww_sin_q(3.1415927f - x);
    if (x <= 4.712389f) return -ww_sin_q(x - 3.1415927f);
    return -ww_sin_q(6.283185307f - x);
}
static float cos_full(float x) { return sin_full(x + 1.5707963f); }

static void su(ww_filter_t *f, float *c, int i, float fc, float k)
{
    fc = ww_clampf(fc, 20, f->sr * .47f);
    const float g = tanf_(3.14159265f * fc / f->sr), a1 = 1 / (1 + g * (g + k));
    c[i * 4] = a1; c[i * 4 + 1] = g * a1; c[i * 4 + 2] = g * g * a1; c[i * 4 + 3] = k;
}

static void lp_bq(ww_bq_t *b, float fc, float q, float sr)
{
    const float w = 6.283185307f * fc / sr, c = cos_full(w), al = sin_full(w) / (2 * q), a0 = 1 + al;
    b->b0 = (1 - c) / 2 / a0; b->b1 = (1 - c) / a0; b->b2 = b->b0; b->a1 = -2 * c / a0; b->a2 = (1 - al) / a0;
}

void ww_filter_reset(ww_filter_t *f)
{
    unsigned char *p = (unsigned char *)f;
    for (unsigned i = 0; i < sizeof *f; i++) p[i] = 0;
    f->fresh = 1;
}

/* computes coefficient targets into c_to, sc_to, ap_to (the plugin's set0) */
static void targets(ww_filter_t *f, float fcut, float res, float drv, float sh)
{
    const int t = f->pt;
    float *c = f->c_to, *sc = f->sc_to;
    for (int i = 0; i < 16; i++) c[i] = 0;
    sc[RES] = res; sc[SH] = sh; sc[MIX] = 1;
    sc[DG] = 1 + drv * 7; sc[MK] = 1.f / ww_exp2(0.5f * ww_log2(sc[DG]));
    fcut = ww_clampf(fcut, 20, f->sr * .45f);
    const float q = 2 - 1.96f * res;
    if (t == 47 || t == 52) { const float g = tanf_(3.14159265f * fcut / f->sr); sc[GG] = g / (1 + g); sc[KFB] = res * 4.2f; }
    else if (t == 48) su(f, c, 0, fcut, 1.35f);
    else if (t == 54) su(f, c, 0, fcut, q);
    else if (t == 55) {
        const float p = ww_clampf(sh, 0, 1) * 4; int i = (int)p; if (i > 3) i = 3;
        const float fr = p - i, k = (2 - 1.85f * res) > .08f ? 2 - 1.85f * res : .08f, sf = ww_clampf(fcut / 1000, .4f, 2.5f);
        for (int j = 0; j < 3; j++) su(f, c, j, ww_clampf(sf * (FORM[i][j] * (1 - fr) + FORM[i + 1][j] * fr), 40, f->sr * .45f), k);
    }
    else if (t == 2 || t == 6 || t == 8 || t == 10) su(f, c, 0, fcut, q);
    else if (t == 3 || t == 7) { su(f, c, 0, fcut, 1.4f); su(f, c, 1, fcut, q); }
    else if (t == 14 || t == 16) { const float g = tanf_(3.14159265f * fcut / f->sr); sc[GG] = g / (1 + g); sc[KFB] = res * 4; }
    else if (t == 19) su(f, c, 0, fcut, 1.0f);
    else if (t == 34) {
        f->n = 8; sc[KFB] = res * .85f;
        for (int i = 0; i < 8; i++) {
            const float fr = ww_clampf(fcut * ww_exp2((i - 4.f) * (sh * .5f + .02f)), 20, f->sr * .45f), tn = tanf_(3.14159265f * fr / f->sr);
            f->ap_to[i] = (1 - tn) / (1 + tn);
        }
    }
    else if (t == 41) {
        const float p = ww_clampf(ww_log2(fcut / 20) / ww_log2(1000.f), 0, 1);
        f->djm = p < .5f ? 0 : 2;
        su(f, c, 0, 20 * ww_pow(1000.f, f->djm == 0 ? p * 2 : (p - .5f) * 2), q);
    }
}

void ww_filter_set(ww_filter_t *f, int type, float fcut, float res, float drv, float sh, float sr)
{
    if (type < 0 || type >= WW_NFILT) type = 0;
    const int changed = type != f->type || sr != f->sr || f->fresh;
    f->type = type; f->pt = PT[type]; f->sr = sr;
    if (changed) {                                    /* the plugin's 2x pre-drive filters, and no ramp from old values */
        lp_bq(&f->up1, sr * .46f, .5412f, sr * 2); lp_bq(&f->up2, sr * .46f, 1.3066f, sr * 2);
    }
    targets(f, fcut, res, drv, sh);
    const float inv = 1.f / WW_BLOCK;
    { const int t = f->pt; f->nc = t == 55 ? 12 : (t == 3 || t == 7) ? 8 : 4; f->nap = t == 34 ? 8 : 0; }
    if (!changed) {                                   /* nothing moved: no ramp at all */
        int same = 1;
        for (int i = 0; i < f->nc && same; i++) same = f->c_to[i] == f->c[i];
        for (int i = 0; i < 8 && same; i++) same = f->sc_to[i] == f->sc[i];
        for (int i = 0; i < f->nap && same; i++) same = f->ap_to[i] == f->ap[i];
        if (same) { f->ramp = 0; return; }
    }
    if (changed) {
        for (int i = 0; i < 16; i++) { f->c[i] = f->c_to[i]; f->dc[i] = 0; }
        for (int i = 0; i < 8; i++) { f->sc[i] = f->sc_to[i]; f->dsc[i] = 0; f->ap[i] = f->ap_to[i]; f->dap[i] = 0; }
        f->fresh = 0;
    } else {
        for (int i = 0; i < 16; i++) f->dc[i] = (f->c_to[i] - f->c[i]) * inv;
        for (int i = 0; i < 8; i++) { f->dsc[i] = (f->sc_to[i] - f->sc[i]) * inv; f->dap[i] = (f->ap_to[i] - f->ap[i]) * inv; }
    }
    f->ramp = changed ? 0 : WW_BLOCK;
}

static float uu(ww_filter_t *f, int ch, int i, float x)
{
    const float *c = f->c + i * 4;
    float *s = f->s[ch] + i * 2;
    const float a1 = c[0], a2 = c[1], a3 = c[2], k = c[3];
    const float v3 = x - s[1], v1 = a1 * s[0] + a2 * v3, v2 = s[1] + a2 * s[0] + a3 * v3;
    s[0] = 2 * v1 - s[0]; s[1] = 2 * v2 - s[1];
    f->r[0] = v2; f->r[1] = v1; f->r[2] = x - k * v1 - v2;
    return k;
}
static float u(ww_filter_t *f, int ch, int i, float x, int m)
{
    const float k = uu(f, ch, i, x);
    return m == 0 ? f->r[0] : m == 1 ? f->r[1] : m == 2 ? f->r[2] : m == 3 ? f->r[0] + f->r[2] : f->r[1] * k;
}
static void lad(ww_filter_t *f, int ch, float xi, int sat)
{
    float *s = f->s[ch];
    const float G = f->sc[GG], k = f->sc[KFB], G2 = G * G, G3 = G2 * G, G4 = G2 * G2, cc = 1 - G;
    const float z1 = s[20], z2 = s[21], z3 = s[22], z4 = s[23];
    float x = (xi - k * cc * (G3 * z1 + G2 * z2 + G * z3 + z4)) / (1 + k * G4);
    if (sat) x = ww_fast_tanh(x * .3f) * 3.333333f;
    float v = (x - z1) * G; const float y1 = v + z1; s[20] = y1 + v;
    v = (y1 - z2) * G; const float y2 = v + z2; s[21] = y2 + v;
    v = (y2 - z3) * G; const float y3 = v + z3; s[22] = y3 + v;
    v = (y3 - z4) * G; const float y4 = v + z4; s[23] = y4 + v;
    s[16] = y1; s[17] = y2; s[18] = y3; s[19] = y4;
}
static float bq(const ww_bq_t *b, float *z, float x)
{
    const float y = b->b0 * x + z[0];
    z[0] = b->b1 * x - b->a1 * y + z[1];
    z[1] = b->b2 * x - b->a2 * y;
    return y;
}
/* the plugin's pre-drive: tanh at twice the rate, filtered up and down */
static float pre(ww_filter_t *f, int ch, float x)
{
    const float dg = f->sc[DG];
    if (dg < 1.0001f) return x;
    const float m = f->sc[MK] * 1.15f;
    float (*z)[2] = f->os_s[ch];
    const float ya = ww_fast_tanh(bq(&f->up2, z[1], bq(&f->up1, z[0], x * 2)) * dg) * m;
    const float yb = ww_fast_tanh(bq(&f->up2, z[1], bq(&f->up1, z[0], 0)) * dg) * m;
    const float o = bq(&f->up2, z[3], bq(&f->up1, z[2], ya));
    bq(&f->up2, z[3], bq(&f->up1, z[2], yb));
    return o;
}

static float one(ww_filter_t *f, int ch, float x)
{
    const float xi = pre(f, ch, x), res = f->sc[RES], sh = f->sc[SH];
    float *s = f->s[ch];
    switch (f->pt) {
    case 2: return u(f, ch, 0, xi, 0);
    case 3: return u(f, ch, 1, u(f, ch, 0, xi, 0), 0);
    case 6: return u(f, ch, 0, xi, 2);
    case 7: return u(f, ch, 1, u(f, ch, 0, xi, 2), 2);
    case 8: return u(f, ch, 0, xi, 4);
    case 10: return u(f, ch, 0, xi, 3);
    case 14: lad(f, ch, xi, 1); return s[19] * (1 + .5f * res);
    case 16: lad(f, ch, xi, 1); return s[18] * 1.4f * (1 + .5f * res);
    case 19: { const float xin = xi - res * 2.2f * ww_fast_tanh(s[0] * 2); return u(f, ch, 0, xin, 0) * (1 + .5f * res); }
    case 47: lad(f, ch, ww_fast_tanh(xi * .9f) * 1.11f, 1); return ww_fast_tanh(s[19] * (1 + .35f * res) * 1.2f) * .85f;
    case 48: { const float xin = xi - res * 2.8f * ww_fast_tanh(s[20] * 2.5f), y = u(f, ch, 0, xin, 0); s[20] = y; return y * (1 + .7f * res); }
    case 54: { const float k = uu(f, ch, 0, xi), lp = f->r[0], bp = f->r[1] * k, hp = f->r[2], m = ww_clampf(sh, 0, 1);
               return m < .5f ? lp * (1 - 2 * m) + bp * 2 * m : bp * (2 - 2 * m) + hp * (2 * m - 1); }
    case 55: return (u(f, ch, 0, xi, 4) + .8f * u(f, ch, 1, xi, 4) + .55f * u(f, ch, 2, xi, 4)) * .7f;
    case 34: { float y = xi + f->sc[KFB] * s[23];
               for (int i = 0; i < f->n; i++) { const float a = f->ap[i], z = -a * y + s[i]; s[i] = y + a * z; y = z; }
               s[23] = y; return (xi + y) * .5f; }
    case 41: return u(f, ch, 0, xi, f->djm);
    }
    return xi;
}

void ww_filter_proc(ww_filter_t *f, float *l, float *r)
{
    if (f->type == 0) return;
    if (f->ramp > 0) {                                 /* only the coefficients this model uses */
        for (int i = 0; i < f->nc; i++) f->c[i] += f->dc[i];
        for (int i = 0; i < 8; i++) f->sc[i] += f->dsc[i];
        for (int i = 0; i < f->nap; i++) f->ap[i] += f->dap[i];
        if (--f->ramp == 0) {
            for (int i = 0; i < f->nc; i++) f->c[i] = f->c_to[i];
            for (int i = 0; i < 8; i++) f->sc[i] = f->sc_to[i];
            for (int i = 0; i < f->nap; i++) f->ap[i] = f->ap_to[i];
        }
    }
    *l = one(f, 0, *l);
    *r = one(f, 1, *r);
}
