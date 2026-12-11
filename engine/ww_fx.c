/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 FX chain. See ww_fx.h. Our own implementations, written for the FM-1's CPU and RAM.
 * The opto, OTT and multiband blocks follow the JPurrr-8000 design (Trance Master 2 values from its spec);
 * thresholds, detector times and make-up rules marked "ours" are our choices, not copied from anything. */
#include "ww_fx.h"
#include "ww_engine.h"
#include "ww_math.h"

typedef struct { float b0, b1, b2, a1, a2; } bq_t;
typedef struct { float z1, z2; } bqs_t;

typedef struct {                     /* a Linkwitz-Riley 4th-order split: two Butterworth 2nd-order sections each way */
    bq_t lp, hp;
    bqs_t l[2][2], h[2][2];          /* [channel][section] */
} xover_t;

typedef struct {                     /* compressor and limiter state for one band */
    float env, gr, slow, held;
    float lim_gr;
} dyn_t;

struct ww_fx_s {
    float sr;
    /* 1 */ bq_t lc, ls, pk, hs; bqs_t lcs[2], lss[2], pks[2], hss[2];
    /* 2 */ float drv_x[2], drv_lp[2], drv_F[2]; int drv_type;
    /* 3 */ int16_t ch_buf[2][WW_CHORUS_LEN]; int ch_w; float ch_ph;
    /* 4 */ int16_t dl_buf[2][WW_DELAY_MAX]; int dl_w; float dl_time, dl_lp[2], dl_hp[2];
          float dl_x[2][80]; int dl_xi, dl_ph; float dl_s[2][40]; int dl_si; int dl_quiet;     /* the 2x decimator and interpolator */
    /* 5 */ int16_t rv_buf[WW_RV_TOTAL]; int rv_off[WW_RV_LINES], rv_len[WW_RV_LINES], rv_w[WW_RV_LINES];
            float rv_lp[WW_RV_LINES], rv_ph; int rv_quiet; int16_t pre_buf[WW_PRE_LEN]; int pre_w; bq_t rv_hp; bqs_t rv_hps;
    /* 6 */ bq_t ds; bqs_t dss[2][16];
    /* 7 */ dyn_t op;
    /* 8 */ xover_t ott_x1, ott_x2; dyn_t ott[3];
    /* 9 */ xover_t mb_x1, mb_x2, mb_x3; dyn_t mb[4];
    /* 10 */ xover_t mono_x; float mono_f; float dc_x[2], dc_y[2]; float clip_x[2], clip_F[2];
             float la[2][WW_LIM_LA]; int la_w, lim_n; float lim_g, lim_peak[WW_LIM_LA];   /* lim_peak: the gain each sample needs */
    float m_opto, m_ott[3], m_mb[4], m_lim;
    float last_lc, last_lo, last_mf, last_mid, last_hi, last_ds_f, last_ds_q, last_rvlc;
};

static ww_fx_t g_fx;
ww_fx_t *ww_fx_instance(void) { return &g_fx; }
unsigned ww_fx_ram_bytes(void) { return (unsigned)sizeof(ww_fx_t); }

/* ------------------------------------------------------------------ helpers */
static void bq_set(bq_t *b, int type, float f, float q, float gdb, float sr)
{
    f = ww_clampf(f, 10, sr * .49f);
    if (q < .05f) q = .05f;
    const float w = 6.283185307f * f / sr, c = ww_cosf(w), sn = ww_sinf(w), al = sn / (2 * q), A = ww_db(gdb * .5f);
    float B0 = 1, B1 = 0, B2 = 0, a0 = 1, A1 = 0, A2 = 0;
    switch (type) {
    case 0: B0 = (1 - c) / 2; B1 = 1 - c; B2 = B0; a0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;          /* low-pass */
    case 1: B0 = (1 + c) / 2; B1 = -(1 + c); B2 = B0; a0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;       /* high-pass */
    case 2: B0 = 1 + al * A; B1 = -2 * c; B2 = 1 - al * A; a0 = 1 + al / A; A1 = -2 * c; A2 = 1 - al / A; break;   /* peak */
    case 3: { const float sq = 2 * ww_exp2(.5f * ww_log2(A)) * al;                                         /* low shelf */
        B0 = A * ((A + 1) - (A - 1) * c + sq); B1 = 2 * A * ((A - 1) - (A + 1) * c); B2 = A * ((A + 1) - (A - 1) * c - sq);
        a0 = (A + 1) + (A - 1) * c + sq; A1 = -2 * ((A - 1) + (A + 1) * c); A2 = (A + 1) + (A - 1) * c - sq; break; }
    case 4: { const float sq = 2 * ww_exp2(.5f * ww_log2(A)) * al;                                         /* high shelf */
        B0 = A * ((A + 1) + (A - 1) * c + sq); B1 = -2 * A * ((A - 1) + (A + 1) * c); B2 = A * ((A + 1) + (A - 1) * c - sq);
        a0 = (A + 1) - (A - 1) * c + sq; A1 = 2 * ((A - 1) - (A + 1) * c); A2 = (A + 1) - (A - 1) * c - sq; break; }
    case 5: B0 = 1 - al; B1 = -2 * c; B2 = 1 + al; a0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;          /* all-pass */
    }
    b->b0 = B0 / a0; b->b1 = B1 / a0; b->b2 = B2 / a0; b->a1 = A1 / a0; b->a2 = A2 / a0;
}
static inline float bq(const bq_t *b, bqs_t *s, float x)
{
    const float y = b->b0 * x + s->z1;
    s->z1 = b->b1 * x - b->a1 * y + s->z2;
    s->z2 = b->b2 * x - b->a2 * y;
    return y;
}
static void xo_set(xover_t *x, float f, float sr) { bq_set(&x->lp, 0, f, .70710678f, 0, sr); bq_set(&x->hp, 1, f, .70710678f, 0, sr); }
static inline void xo(xover_t *x, int ch, float in, float *lo, float *hi)
{
    *lo = bq(&x->lp, &x->l[ch][1], bq(&x->lp, &x->l[ch][0], in));
    *hi = bq(&x->hp, &x->h[ch][1], bq(&x->hp, &x->h[ch][0], in));
}
static inline float coef(float ms, float sr) { return ms <= 0 ? 1.f : 1.f - ww_exp(-1000.f / (ms * sr)); }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float absf(float a) { return a < 0 ? -a : a; }

static inline int wrap(int i, int len) { while (i < 0) i += len; while (i >= len) i -= len; return i; }   /* no divide */
static inline void ring_put(int16_t *b, int len, int i, float v)
{
    (void)len;
    v *= 16384.f;
    b[i] = (int16_t)(v > 32767.f ? 32767.f : v < -32767.f ? -32767.f : v);
}
/* the half-band filter of the delay's 2x down and up sampling: 39 taps, the odd ones (offset 1, 3, ... 19), flat to
 * 8.4 kHz within 0.001 dB, -81 dB from 13.7 kHz (remez); the even ones are 0 and the centre 0.5 */
static const float HB[10] = {0.315646942f, -0.0983442775f, 0.0514583515f, -0.0297912802f, 0.0173409059f,
                             -0.00970211815f, 0.0050437008f, -0.00234377017f, 0.000914687996f, -0.000265894405f};
/* 4-point Hermite read, pos samples (fractional) into the ring */
static inline float ring_get4(const int16_t *b, int len, float pos)
{
    int i = (int)pos; if ((float)i > pos) i--; const float f = pos - (float)i;
    i = wrap(i, len);
    const int im = i == 0 ? len - 1 : i - 1, i1 = i + 1 == len ? 0 : i + 1, i2 = i1 + 1 == len ? 0 : i1 + 1;
    const float xm = b[im], x0 = b[i], x1 = b[i1], x2 = b[i2];
    const float c1 = .5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.f * x1 - .5f * x2, c3 = .5f * (x2 - xm) + 1.5f * (x0 - x1);
    return (((c3 * f + c2) * f + c1) * f + x0) * (1.f / 16384.f);
}
static inline float ring_get(const int16_t *b, int len, float pos)      /* pos samples back from w, fractional */
{
    int i = (int)pos; if ((float)i > pos) i--; const float f = pos - (float)i;      /* floor: a negative position must not extrapolate */
    i = wrap(i, len);
    const int j = i + 1 == len ? 0 : i + 1;
    return (b[i] + (b[j] - b[i]) * f) * (1.f / 16384.f);
}

/* ------------------------------------------------------------------ setup */
void ww_fx_init(ww_fx_t *fx, float sr)
{
    uint8_t *p = (uint8_t *)fx;
    for (unsigned i = 0; i < sizeof *fx; i++) p[i] = 0;
    fx->sr = sr;
    static const int lens[WW_RV_LINES] = {1031, 1327, 1523, 1871, 2113, 2381, 2659, 2917};
    int off = 0;
    for (int i = 0; i < WW_RV_LINES; i++) { fx->rv_off[i] = off; fx->rv_len[i] = lens[i] + 64; off += fx->rv_len[i]; }
    xo_set(&fx->ott_x1, 88, sr); xo_set(&fx->ott_x2, 2500, sr);
    xo_set(&fx->mb_x1, 113, sr); xo_set(&fx->mb_x2, 1374, sr); xo_set(&fx->mb_x3, 8152, sr);
    fx->lim_g = 1;
    for (int j = 0; j < WW_LIM_LA; j++) fx->lim_peak[j] = 1;
    fx->last_lc = fx->last_lo = fx->last_mf = fx->last_mid = fx->last_hi = -999;
    fx->last_ds_f = fx->last_ds_q = fx->last_rvlc = -999;
    fx->mono_f = -1;
}

/* ------------------------------------------------------------------ dynamics */
/* level in dB from a peak-ish detector */
static float detect(float *env, float x, float att, float rel)
{
    const float a = absf(x);
    *env += (a > *env ? att : rel) * (a - *env);
    return ww_todb(*env);
}
/* a compressor's gain reduction (dB, <= 0) moves toward its target: attack when deeper, release when shallower.
 * auto release (ours): fast 50 ms right after a hit, sliding to 500 ms the longer the reduction lasts. */
static float gr_follow(dyn_t *d, float target, float att, float rel, int auto_rel, float sr)
{
    if (target < d->gr) d->gr += (target - d->gr) * att;
    else {
        float r = rel;
        if (auto_rel) { d->held += (d->gr < -1.f ? 1.f : -2.f) * (WW_BLOCK / sr) / 0.5f; d->held = ww_clampf(d->held, 0, 1); r = coef(50.f + 450.f * d->held, sr); }
        d->gr += (target - d->gr) * r;
    }
    return d->gr;
}
static inline float knee_gr(float lvl, float thr, float ratio, float knee)   /* downward, soft knee */
{
    const float over = lvl - thr;
    if (over <= -knee * .5f) return 0;
    if (over >= knee * .5f) return -over * (1 - 1 / ratio);
    const float x = over + knee * .5f;
    return -(1 - 1 / ratio) * x * x / (2 * knee);
}

/* ------------------------------------------------------------------ the chain */
void ww_fx_process(ww_fx_t *fx, const void *eng, float *L, float *R)
{
    const ww_engine_t *e = (const ww_engine_t *)eng;
    const float sr = fx->sr;
#define P(id) (e->p[WW_P_##id])
#define G(id) (e->gl[WW_P_##id].cur)

    /* 1 low cut and EQ: low cut 12 dB/oct, low shelf 120 Hz, mid peak, high shelf 8 kHz */
    if (G(LOWCUT) != fx->last_lc) { bq_set(&fx->lc, 1, G(LOWCUT), .7071f, 0, sr); fx->last_lc = G(LOWCUT); }
    if (G(EQLO) != fx->last_lo) { bq_set(&fx->ls, 3, 120, .7071f, G(EQLO), sr); fx->last_lo = G(EQLO); }
    if (G(EQMF) != fx->last_mf || G(EQMID) != fx->last_mid) { bq_set(&fx->pk, 2, G(EQMF), .8f, G(EQMID), sr); fx->last_mf = G(EQMF); fx->last_mid = G(EQMID); }
    if (G(EQHI) != fx->last_hi) { bq_set(&fx->hs, 4, 8000, .7071f, G(EQHI), sr); fx->last_hi = G(EQHI); }
    const int eq_on = absf(G(EQLO)) > .01f || absf(G(EQMID)) > .01f || absf(G(EQHI)) > .01f, lc_on = G(LOWCUT) > 20.5f;
    if (eq_on || lc_on) for (int i = 0; i < WW_BLOCK; i++) {
        float x[2] = {L[i], R[i]};
        for (int c = 0; c < 2; c++) {
            float y = lc_on ? bq(&fx->lc, &fx->lcs[c], x[c]) : x[c];
            if (eq_on) y = bq(&fx->hs, &fx->hss[c], bq(&fx->pk, &fx->pks[c], bq(&fx->ls, &fx->lss[c], y)));
            x[c] = y;
        }
        L[i] = x[0]; R[i] = x[1];
    }

    /* 2 drive: ADAA1 curves, level matched (1 / sqrt of the gain, as the plugin's filter drive), tone, mix */
    const float drv = G(DRV);
    if (drv > 1e-4f) {
        const int type = (int)P(DRVTYPE);
        #define LCB(v) (absf((v) + .15f) + ww_log2(1.f + ww_exp(-2.f * absf((v) + .15f))) * .69314718f - .69314718f)
        #define TF(v) (absf(v) - ww_log2(1.f + absf(v)) * .69314718f)
        #define HF(v) (absf(v) <= 1 ? (v) * (v) * .5f : absf(v) - .5f)
        #define DF(v) (type == 0 ? LCB(v) : type == 1 ? TF(v) : HF(v))
        if (type != fx->drv_type) { fx->drv_type = type; for (int c = 0; c < 2; c++) fx->drv_F[c] = DF(fx->drv_x[c]); }
        const float pre = 1.f + drv * 15.f, mk = 1.f / ww_exp2(.5f * ww_log2(pre)), mix = G(DRVMIX);
        const float tl = coef(1000.f / (6.283185f * (2000.f + 18000.f * G(DRVTONE))), sr);
        for (int i = 0; i < WW_BLOCK; i++) {
            float *io[2] = {&L[i], &R[i]};
            for (int c = 0; c < 2; c++) {
                const float in = *io[c], x = in * pre, xp = fx->drv_x[c], d = x - xp;
                /* tube: tanh with a bias for a touch of even harmonics (removed again); tape: x / (1 + |x|); hard: clip */
                const float F = DF(x), m = (x + xp) * .5f;
                float y = (absf(d) > 1e-4f) ? (F - fx->drv_F[c]) / d
                        : type == 0 ? ww_fast_tanh(m + .15f) : type == 1 ? m / (1.f + absf(m)) : ww_clampf(m, -1, 1);
                if (type == 0) y -= ww_fast_tanh(.15f);
                fx->drv_x[c] = x; fx->drv_F[c] = F;
                fx->drv_lp[c] += (y * mk - fx->drv_lp[c]) * tl;
                *io[c] = in + (fx->drv_lp[c] - in) * mix;
            }
        }
        #undef LCB
        #undef TF
        #undef HF
        #undef DF
    }

    /* 3 chorus: modulated delays. classic: one voice a side, opposite phase; wide: two a side; ensemble: three, 120 degrees */
    const float chmix = G(CHMIX);
    if (chmix > 1e-4f) {
        const int mode = (int)P(CHMODE), nv = mode == 0 ? 1 : mode == 1 ? 2 : 3;
        const float depth = G(CHDEPTH) * .005f * sr, base = .007f * sr, dph = P(CHRATE) / sr;
        for (int i = 0; i < WW_BLOCK; i++) {
            ring_put(fx->ch_buf[0], WW_CHORUS_LEN, fx->ch_w, L[i]);
            ring_put(fx->ch_buf[1], WW_CHORUS_LEN, fx->ch_w, R[i]);
            float wl = 0, wr = 0;
            for (int k = 0; k < nv; k++) {
                const float ph = fx->ch_ph + (float)k / (float)nv;
                const float ml = base + depth * (.5f + .5f * ww_sinf(6.2831853f * ph));
                const float mr = base + depth * (.5f + .5f * ww_sinf(6.2831853f * (ph + .5f)));
                wl += ring_get(fx->ch_buf[0], WW_CHORUS_LEN, (float)fx->ch_w - ml);
                wr += ring_get(fx->ch_buf[1], WW_CHORUS_LEN, (float)fx->ch_w - mr);
            }
            wl /= (float)nv; wr /= (float)nv;
            L[i] = L[i] * (1 - .5f * chmix) + wl * chmix * .7f;
            R[i] = R[i] * (1 - .5f * chmix) + wr * chmix * .7f;
            if (++fx->ch_w == WW_CHORUS_LEN) fx->ch_w = 0;
            fx->ch_ph += dph; if (fx->ch_ph >= 1) fx->ch_ph -= 1;
        }
    }

    /* 4 delay: tempo synced, ping-pong, feedback darkened by Tone and cleaned under 150 Hz (mix ready). It runs at half
     * the rate (half-band down and up sampling, echoes flat to 8.4 kHz) so 0.75 s fits in 66 KB; its delay time is held
     * on a whole half-rate sample once it has settled, so the echoes are not softened by interpolation */
    const float dlmix = G(DLMIX);
    if (dlmix > 1e-4f || fx->dl_quiet < 64) {          /* after the mix goes to 0: until the echoes are silent */
        float dl_pk = 0;
        const float hsr = sr * .5f;
        float t = ww_div_beats[(int)P(DLDIV)] * 60.f / P(TEMPO) * hsr - 19.f;      /* 19: the two half-band filters */
        if (t > WW_DELAY_MAX - 4) t = WW_DELAY_MAX - 4;
        if (t < 2) t = 2;
        t = (float)(int)(t + .5f);
        if (fx->dl_time <= 0) fx->dl_time = t;
        const float lpk = coef(1000.f / (6.283185f * (1500.f + 14000.f * G(DLTONE))), hsr), hpk = coef(1000.f / (6.283185f * 150.f), hsr);
        const float fb = G(DLFB);
        const int ping = P(DLPING) >= .5f;
        const float in = dlmix > 1e-4f ? 1.f : 0.f;
        for (int i = 0; i < WW_BLOCK; i++) {
            /* into the decimator */
            const int xi = fx->dl_xi = fx->dl_xi + 1 == 40 ? 0 : fx->dl_xi + 1;
            /* each history twice (at i and i + 40), so the filter reads it in one piece, no wrap */
            if (ping) { fx->dl_x[0][xi] = fx->dl_x[0][xi + 40] = (L[i] + R[i]) * .5f * in; fx->dl_x[1][xi] = fx->dl_x[1][xi + 40] = 0; }
            else { fx->dl_x[0][xi] = fx->dl_x[0][xi + 40] = L[i] * in; fx->dl_x[1][xi] = fx->dl_x[1][xi + 40] = R[i] * in; }
            float wl, wr;
            fx->dl_ph ^= 1;
            if (fx->dl_ph) {
                /* a half-rate step: decimate, read, filter the feedback, write */
                float xd[2];
                for (int c = 0; c < 2; c++) {
                    const float *x = fx->dl_x[c] + xi + 21;              /* the centre tap, 19 samples back */
                    float acc = .5f * x[0];
                    for (int k = 0; k < 10; k++) acc += HB[k] * (x[-(2 * k + 1)] + x[2 * k + 1]);
                    xd[c] = acc;
                }
                const float dd = t - fx->dl_time;
                if (dd > .01f || dd < -.01f) fx->dl_time += dd * .001f; else fx->dl_time = t;   /* time changes slide, then hold */
                const float rp = (float)fx->dl_w - fx->dl_time;
                const float rl = ring_get4(fx->dl_buf[0], WW_DELAY_MAX, rp);
                const float rr = ring_get4(fx->dl_buf[1], WW_DELAY_MAX, rp);
                fx->dl_lp[0] += (rl - fx->dl_lp[0]) * lpk; fx->dl_lp[1] += (rr - fx->dl_lp[1]) * lpk;
                fx->dl_hp[0] += (fx->dl_lp[0] - fx->dl_hp[0]) * hpk; fx->dl_hp[1] += (fx->dl_lp[1] - fx->dl_hp[1]) * hpk;
                const float fl = fx->dl_lp[0] - fx->dl_hp[0], fr = fx->dl_lp[1] - fx->dl_hp[1];
                if (ping) { ring_put(fx->dl_buf[0], WW_DELAY_MAX, fx->dl_w, xd[0] + fr * fb); ring_put(fx->dl_buf[1], WW_DELAY_MAX, fx->dl_w, fl * fb); }
                else { ring_put(fx->dl_buf[0], WW_DELAY_MAX, fx->dl_w, xd[0] + fl * fb); ring_put(fx->dl_buf[1], WW_DELAY_MAX, fx->dl_w, xd[1] + fr * fb); }
                if (++fx->dl_w == WW_DELAY_MAX) fx->dl_w = 0;
                /* out through the interpolator: the odd taps */
                const int si = fx->dl_si = fx->dl_si + 1 == 20 ? 0 : fx->dl_si + 1;
                fx->dl_s[0][si] = fx->dl_s[0][si + 20] = rl; fx->dl_s[1][si] = fx->dl_s[1][si + 20] = rr;
                float yo[2];
                for (int c = 0; c < 2; c++) {
                    const float *sh = fx->dl_s[c] + si + 11;
                    float acc = 0;
                    for (int k = 1; k <= 10; k++) acc += HB[k - 1] * (sh[-k] + sh[k - 1]);
                    yo[c] = 2.f * acc;
                }
                wl = yo[0]; wr = yo[1];
                dl_pk = maxf(dl_pk, absf(rl) + absf(rr) + absf(xd[0]) + absf(xd[1]));
            } else {
                wl = fx->dl_s[0][fx->dl_si + 11]; wr = fx->dl_s[1][fx->dl_si + 11];
            }
            L[i] += wl * dlmix; R[i] += wr * dlmix;
        }
        fx->dl_quiet = dlmix > 1e-4f || dl_pk > 3e-5f ? 0 : fx->dl_quiet + 1;
    }

    /* 5 reverb: 8-line feedback delay network (Householder mix), damped and slowly modulated; input low cut (mix ready) */
    const float rvmix = G(RVMIX);
    if (rvmix > 1e-4f || fx->rv_quiet < 64) {          /* after the mix goes to 0: until the tail is silent */
        if (G(RVLOCUT) != fx->last_rvlc) { bq_set(&fx->rv_hp, 1, G(RVLOCUT), .7071f, 0, sr); fx->last_rvlc = G(RVLOCUT); }
        const float t60 = .3f + G(RVSIZE) * G(RVSIZE) * 8.f;              /* decay, seconds */
        const float dmp = coef(1000.f / (6.283185f * (1500.f + 16000.f * (1 - G(RVDAMP)))), sr);
        const float pre = P(RVPRE) * .001f * sr;
        float gfb[WW_RV_LINES];
        for (int k = 0; k < WW_RV_LINES; k++) gfb[k] = ww_db(-60.f * (float)(fx->rv_len[k] - 64) / (t60 * sr));
        /* the lines' slow modulation (0.7 Hz, 24 +- 20 samples): its value at this block's start and end, linear between */
        float mod0[WW_RV_LINES], dmod[WW_RV_LINES];
        const float ph1 = fx->rv_ph + .7f * WW_BLOCK / sr;
        for (int k = 0; k < WW_RV_LINES; k++) {
            mod0[k] = 24.f + 20.f * ww_sinf(6.2831853f * (fx->rv_ph + (float)k * .125f));
            dmod[k] = (24.f + 20.f * ww_sinf(6.2831853f * (ph1 + (float)k * .125f)) - mod0[k]) * (1.f / WW_BLOCK);
        }
        fx->rv_ph = ph1 >= 1 ? ph1 - 1 : ph1;
        float rv_pk = 0;
        for (int i = 0; i < WW_BLOCK; i++) {
            const float in = bq(&fx->rv_hp, &fx->rv_hps, (L[i] + R[i]) * .5f) * (rvmix > 1e-4f ? 1.f : 0.f);
            fx->pre_buf[fx->pre_w] = (int16_t)ww_clampf(in * 16384.f, -32767, 32767);
            const float x = ring_get(fx->pre_buf, WW_PRE_LEN, (float)fx->pre_w - (pre < 1 ? 1 : pre));
            if (++fx->pre_w == WW_PRE_LEN) fx->pre_w = 0;
            float o[WW_RV_LINES], sum = 0;
            for (int k = 0; k < WW_RV_LINES; k++) {
                const float back = (float)(fx->rv_len[k] - 64) - (mod0[k] + dmod[k] * (float)i) + 32.f;
                float y = ring_get(fx->rv_buf + fx->rv_off[k], fx->rv_len[k], (float)fx->rv_w[k] - back);
                fx->rv_lp[k] += (y - fx->rv_lp[k]) * dmp;
                o[k] = fx->rv_lp[k] * gfb[k];
                sum += o[k];
            }
            sum *= 2.f / WW_RV_LINES;
            for (int k = 0; k < WW_RV_LINES; k++) {
                ring_put(fx->rv_buf + fx->rv_off[k], fx->rv_len[k], fx->rv_w[k], o[k] - sum + x * ((k & 1) ? .5f : -.5f) * 1.2f);
                if (++fx->rv_w[k] == fx->rv_len[k]) fx->rv_w[k] = 0;
            }
            const float wl = o[0] - o[2] + o[4] - o[6] + .5f * (o[1] + o[5]);
            const float wr = o[1] - o[3] + o[5] - o[7] + .5f * (o[2] + o[6]);
            L[i] += wl * .35f * rvmix; R[i] += wr * .35f * rvmix;
            rv_pk = maxf(rv_pk, absf(wl) + absf(wr) + absf(in));
        }
        fx->rv_quiet = rvmix > 1e-4f || rv_pk > 3e-5f ? 0 : fx->rv_quiet + 1;
    }

    /* 6 disperser: 16 all-pass stages at one frequency; the amount picks how many, crossfading between stages */
    const float dsa = G(DSAMT);
    if (dsa > 1e-4f) {
        const float q = .5f + G(DSPINCH) * 7.5f;
        if (G(DSFREQ) != fx->last_ds_f || q != fx->last_ds_q) { bq_set(&fx->ds, 5, G(DSFREQ), q, 0, sr); fx->last_ds_f = G(DSFREQ); fx->last_ds_q = q; }
        const float st = dsa * 16.f;
        const int n = (int)st; const float fr = st - (float)n;
        for (int c = 0; c < 2; c++) for (int k = n + 1; k < 16; k++) fx->dss[c][k].z1 = fx->dss[c][k].z2 = 0;
        for (int i = 0; i < WW_BLOCK; i++) {
            float *io[2] = {&L[i], &R[i]};
            for (int c = 0; c < 2; c++) {
                float y = *io[c], a = y, b = y;             /* a: after n stages, b: after n + 1 */
                const int last = n < 16 ? n : 15;
                for (int k = 0; k <= last; k++) { y = bq(&fx->ds, &fx->dss[c][k], y); if (k == n - 1) a = y; if (k == n) b = y; }
                if (n >= 16) a = b = y;
                *io[c] = a + (b - a) * fr;
            }
        }
    }

    /* 7 opto leveller: LA-2A style. Peak reduction sets the threshold, about 3:1 soft knee, 10 ms attack,
     * two-stage release (fast then slow, longer after long reduction). Gain 50 = 0 dB. (ours) */
    if (P(OPTO) >= .5f) {
        const float thr = -G(OPPEAK) * .4f, mk = ww_db((G(OPGAIN) - 50.f) * .4f), mix = G(OPMIX);
        const float att = coef(10.f, sr / WW_BLOCK * 1.f) , rel = coef(60.f, sr / WW_BLOCK);
        float pk = 0;
        for (int i = 0; i < WW_BLOCK; i++) pk = maxf(pk, maxf(absf(L[i]), absf(R[i])));
        const float lvl = detect(&fx->op.env, pk, coef(5.f, sr / WW_BLOCK), coef(80.f, sr / WW_BLOCK));
        const float g0 = fx->op.gr;
        const float tgt = knee_gr(lvl, thr, 3.f, 10.f);
        float gr = gr_follow(&fx->op, tgt, att, rel, 1, sr);
        fx->m_opto = gr;
        const float a0 = ww_db(g0) * mk, a1 = ww_db(gr) * mk, da = (a1 - a0) / WW_BLOCK;
        float a = a0;
        for (int i = 0; i < WW_BLOCK; i++) { a += da; L[i] = L[i] + (L[i] * a - L[i]) * mix; R[i] = R[i] + (R[i] * a - R[i]) * mix; }
    } else fx->m_opto = 0;

    /* 8 OTT squeeze: 3 bands (88 Hz, 2.5 kHz). Each band: downward above -26 dB at 66:1, upward below -40 dB at 4.17:1
     * (up to +18 dB). Depth blends per band, so the crossovers' phase is the same wet and dry. (thresholds ours) */
    const float ott = G(OTT);
    if (ott > 1e-4f) {
        float band[3][2][WW_BLOCK];
        for (int i = 0; i < WW_BLOCK; i++) {
            float x[2] = {L[i], R[i]};
            for (int c = 0; c < 2; c++) {
                float lo, rest, mid, hi;
                xo(&fx->ott_x1, c, x[c], &lo, &rest);
                xo(&fx->ott_x2, c, rest, &mid, &hi);
                band[0][c][i] = lo; band[1][c][i] = mid; band[2][c][i] = hi;
            }
        }
        static const float att_ms[3] = {13.5f, 22.4f, 13.5f}, rel_ms[3] = {132.f, 282.f, 132.f};
        const float up = G(OTTUP), dn = G(OTTDN);
        for (int b = 0; b < 3; b++) {
            float pk = 0;
            for (int i = 0; i < WW_BLOCK; i++) pk = maxf(pk, maxf(absf(band[b][0][i]), absf(band[b][1][i])));
            const float lvl = detect(&fx->ott[b].env, pk, coef(att_ms[b], sr / WW_BLOCK), coef(rel_ms[b], sr / WW_BLOCK));
            float tgt = 0;
            if (lvl > -26.f) tgt = -(lvl + 26.f) * (1 - 1 / 66.f) * dn;
            else if (lvl < -40.f && lvl > -80.f) { tgt = (-40.f - lvl) * (1 - 1 / 4.17f) * up; if (tgt > 18) tgt = 18; }
            const float g0 = fx->ott[b].gr;
            fx->ott[b].gr += (tgt - fx->ott[b].gr) * coef(tgt < fx->ott[b].gr ? att_ms[b] : rel_ms[b], sr / WW_BLOCK);
            const int skip = b == 0 && P(OTTLOW) < .5f;
            fx->m_ott[b] = skip ? 0 : fx->ott[b].gr;
            const float a0 = skip ? 1.f : 1.f + ott * (ww_db(g0) - 1.f), a1 = skip ? 1.f : 1.f + ott * (ww_db(fx->ott[b].gr) - 1.f);
            const float da = (a1 - a0) / WW_BLOCK;
            float a = a0;
            for (int i = 0; i < WW_BLOCK; i++) { a += da; band[b][0][i] *= a; band[b][1][i] *= a; }
        }
        for (int i = 0; i < WW_BLOCK; i++) {
            L[i] = band[0][0][i] + band[1][0][i] + band[2][0][i];
            R[i] = band[0][1][i] + band[1][1][i] + band[2][1][i];
        }
    }

    /* 9 multiband compressor and limiter, Trance Master 2: crossovers 113, 1374, 8152 Hz; ratios 4.74, 4.60, 2.83, 5.75;
     * attacks 0.5, 40, 15.2, 10.7 ms; releases 3.09 ms, AUTO, AUTO, 38.86 ms; band limiters AUTO, 50, 50, 50 ms; mix 75 %;
     * low band off. Thresholds -18 dB and auto make-up of half the reduction at -6 dB are ours (the preset's own
     * thresholds were not in the reference). Mix blends per band. */
    if (P(MB) >= .5f) {
        static const float ratio[4] = {4.74f, 4.60f, 2.83f, 5.75f}, att_ms[4] = {.5f, 40.f, 15.2f, 10.7f};
        static const float rel_ms[4] = {3.09f, 0, 0, 38.86f}, lrel_ms[4] = {0, 50.f, 50.f, 50.f};
        const float inG = ww_db(G(MBIN)), mix = G(MBMIX), thr = -18.f;
        float band[4][2][WW_BLOCK];
        for (int i = 0; i < WW_BLOCK; i++) {
            float x[2] = {L[i] * inG, R[i] * inG};
            for (int c = 0; c < 2; c++) {
                float b0, r1, b1, r2, b2, b3;
                xo(&fx->mb_x1, c, x[c], &b0, &r1);
                xo(&fx->mb_x2, c, r1, &b1, &r2);
                xo(&fx->mb_x3, c, r2, &b2, &b3);
                band[0][c][i] = b0; band[1][c][i] = b1; band[2][c][i] = b2; band[3][c][i] = b3;
            }
        }
        for (int b = 0; b < 4; b++) {
            const int on = b > 0 || P(MBLOW) >= .5f;
            float pk = 0;
            for (int i = 0; i < WW_BLOCK; i++) pk = maxf(pk, maxf(absf(band[b][0][i]), absf(band[b][1][i])));
            const float lvl = detect(&fx->mb[b].env, pk, 1.f, coef(5.f, sr / WW_BLOCK));
            const float tgt = knee_gr(lvl, thr, ratio[b], 6.f);
            const float g0 = fx->mb[b].gr + fx->mb[b].lim_gr;
            gr_follow(&fx->mb[b], tgt, coef(att_ms[b], sr / WW_BLOCK), coef(rel_ms[b] > 0 ? rel_ms[b] : 200.f, sr / WW_BLOCK), rel_ms[b] <= 0, sr);
            const float mk = -thr * (1 - 1 / ratio[b]) * .5f * .333f;                  /* auto make-up (ours) */
            /* band limiter at 0 dB: what is still over after the compressor and make-up */
            const float over = lvl + fx->mb[b].gr + mk;
            const float lt = over > 0 ? -over : 0;
            if (lt < fx->mb[b].lim_gr) fx->mb[b].lim_gr = lt;
            else fx->mb[b].lim_gr += (lt - fx->mb[b].lim_gr) * coef(lrel_ms[b] > 0 ? lrel_ms[b] : 50.f + 450.f * fx->mb[b].held, sr / WW_BLOCK);
            const float g1 = fx->mb[b].gr + fx->mb[b].lim_gr;
            fx->m_mb[b] = on ? g1 : 0;
            const float a0 = on ? 1.f + mix * (ww_db(g0 + mk) - 1.f) : 1.f, a1 = on ? 1.f + mix * (ww_db(g1 + mk) - 1.f) : 1.f;
            const float da = (a1 - a0) / WW_BLOCK;
            float a = a0;
            for (int i = 0; i < WW_BLOCK; i++) { a += da; band[b][0][i] *= a; band[b][1][i] *= a; }
        }
        const float og = 1.f / inG;
        for (int i = 0; i < WW_BLOCK; i++) {
            L[i] = (band[0][0][i] + band[1][0][i] + band[2][0][i] + band[3][0][i]) * og;
            R[i] = (band[0][1][i] + band[1][1][i] + band[2][1][i] + band[3][1][i]) * og;
        }
    }

    /* 10 output stage */
    const float mf = P(MONOB);
    if (mf > 10.f && mf != fx->mono_f) { xo_set(&fx->mono_x, mf, sr); fx->mono_f = mf; }
    const float width = G(WIDTH), clip = G(CLIP), master = ww_db(G(MASTER)), ceil = ww_db(P(CEIL));
    const float cdrive = ww_db(clip * 6.f), cinv = 1.f / ceil;     /* clipper: up to +6 dB into a tanh that tops out at the ceiling */
    const float lim_rel = coef(80.f, sr);
    for (int i = 0; i < WW_BLOCK; i++) {
        float l = L[i], r = R[i];
        if (mf > 10.f) {                          /* bass below MONOB to mono (mix ready basses) */
            float ll, lh, rl, rh;
            xo(&fx->mono_x, 0, l, &ll, &lh);
            xo(&fx->mono_x, 1, r, &rl, &rh);
            const float m = (ll + rl) * .5f;
            l = m + lh; r = m + rh;
        }
        if (width != 1.f) { const float m = (l + r) * .5f, s = (l - r) * .5f * width; l = m + s; r = m - s; }
        /* DC blocker at about 10 Hz */
        const float k = 1.f - 6.2831853f * 10.f / sr;
        float y = l - fx->dc_x[0] + k * fx->dc_y[0]; fx->dc_x[0] = l; fx->dc_y[0] = y; l = y;
        y = r - fx->dc_x[1] + k * fx->dc_y[1]; fx->dc_x[1] = r; fx->dc_y[1] = y; r = y;
        l *= master; r *= master;
        if (clip > 1e-4f) {                       /* loudness clipper: +0..6 dB into ceiling * tanh(x / ceiling), ADAA1 */
            float *io[2] = {&l, &r};
            for (int c = 0; c < 2; c++) {
                const float x = *io[c] * cdrive * cinv, xp = fx->clip_x[c], d = x - xp;
                const float F = absf(x) + ww_log2(1.f + ww_exp(-2.f * absf(x))) * .69314718f - .69314718f;   /* log cosh */
                const float yy = (absf(d) > 1e-4f) ? (F - fx->clip_F[c]) / d : ww_fast_tanh((x + xp) * .5f);
                fx->clip_x[c] = x; fx->clip_F[c] = F;
                *io[c] = yy * ceil;
            }
        }
        /* look-ahead limiter: the gain each sample needs is known LA samples early; the gain moves to the
         * lowest need in the window fast enough to be there when that sample comes out */
        fx->la[0][fx->la_w] = l; fx->la[1][fx->la_w] = r;
        const float pk = maxf(absf(l), absf(r));
        if (fx->lim_peak[fx->la_w] < 1.f) fx->lim_n--;
        fx->lim_peak[fx->la_w] = pk > ceil ? ceil / pk : 1.f;
        if (fx->lim_peak[fx->la_w] < 1.f) fx->lim_n++;
        float need = 1.f;
        if (fx->lim_n > 0) for (int j = 0; j < WW_LIM_LA; j++) if (fx->lim_peak[j] < need) need = fx->lim_peak[j];
        if (need < fx->lim_g) fx->lim_g += (need - fx->lim_g) * .15f;
        else fx->lim_g += (need - fx->lim_g) * lim_rel;
        const int rd = fx->la_w + 1 == WW_LIM_LA ? 0 : fx->la_w + 1;
        float ol = fx->la[0][rd] * fx->lim_g, orr = fx->la[1][rd] * fx->lim_g;
        ol = ww_clampf(ol, -ceil, ceil); orr = ww_clampf(orr, -ceil, ceil);   /* safety: never over the ceiling */
        fx->la_w = rd;
        L[i] = ol; R[i] = orr;
    }
    fx->m_lim = ww_todb(fx->lim_g);
#undef P
#undef G
}

void ww_fx_meters(const ww_fx_t *fx, float *opto, float *ott3, float *mb4, float *lim)
{
    if (opto) *opto = fx->m_opto;
    if (ott3) for (int i = 0; i < 3; i++) ott3[i] = fx->m_ott[i];
    if (mb4) for (int i = 0; i < 4; i++) mb4[i] = fx->m_mb[i];
    if (lim) *lim = fx->m_lim;
}
