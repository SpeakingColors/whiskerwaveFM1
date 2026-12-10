/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 engine. See ww_engine.h. Ported from the WhiskerWave plugin (SpeakingColors/Whiskerwave-vst):
 * the unison laws and the envelope from src/Voice.h and src/Mod.h, the table read from src/Voice.h tableRead
 * (frame crossfade, the level picked from the top frequency); 4-point Hermite where the plugin reads linearly
 * from 2048-sample frames (ours are shorter). */
#include "ww_engine.h"
#include "ww_math.h"
#include "ww_tables.h"

#define Q15 32768
#define Q30 (1 << 30)

static const float DEF[WW_NPARAMS] = {
    [WW_P_TABLE] = 0, [WW_P_POS] = 0, [WW_P_OCT] = 0, [WW_P_SEMI] = 0, [WW_P_FINE] = 0,
    [WW_P_LEVEL] = 0.75f, [WW_P_RND] = 1, [WW_P_UNI] = 1, [WW_P_UDET] = 0.25f, [WW_P_UMODE] = 0,
    [WW_P_UBLEND] = 0.5f, [WW_P_USPREAD] = 0.7f,
    [WW_P_ATK] = 2, [WW_P_HOLD] = 0, [WW_P_DEC] = 400, [WW_P_SUS] = 0.7f, [WW_P_REL] = 180,
    [WW_P_ACURVE] = 0, [WW_P_CURVE] = -0.4f, [WW_P_VELSENS] = 0, [WW_P_POLY] = WW_MAX_VOICES, [WW_P_MASTER] = -6,
};

/* the plugin's JP Super stack (src/Voice.h JPOFF, JPC, jpCen, jpSide) */
static const float JPOFF[6] = {-0.11002313f, -0.06288439f, -0.01952356f, 0.01991221f, 0.06216538f, 0.10745242f};
static const double JPC[12] = {10028.7312891634, -50818.8652045924, 111363.4808729368, -138150.6761080548, 106649.6679158292,
                               -53046.9642751875, 17019.9518580080, -3425.0836591318, 404.2703938388, -24.1878824391,
                               0.6717417634, 0.0030115596};
static float jp_curve(float x) { double y = 0; for (int i = 0; i < 12; i++) y = y * x + JPC[i]; return y > 0 ? (float)y : 0.f; }
static float jp_cen(float m) { return -0.55366f * m + 0.99785f; }
static float jp_side(float m) { return -0.73764f * m * m + 1.2841f * m + 0.044372f; }

static uint32_t rnd32(ww_engine_t *e) { uint32_t x = e->rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return e->rng = x; }

/* ------------------------------------------------------------------ glides (knob smoothing) */
static void glide_set(ww_glide_t *g, float v, float blocks)
{
    g->target = v;
    g->left = (int)(blocks + 0.5f);
    if (g->left < 1) { g->cur = v; g->left = 0; g->step = 0; return; }
    g->step = (v - g->cur) / (float)g->left;
}
static void glide_jump(ww_glide_t *g, float v) { g->cur = g->target = v; g->step = 0; g->left = 0; }
static float glide_tick(ww_glide_t *g)                     /* once a block: the value at the block's end */
{
    if (g->left > 0) { g->cur += g->step; if (--g->left == 0) g->cur = g->target; }
    return g->cur;
}

/* ------------------------------------------------------------------ envelope (the plugin's digital ADSR, Env.tick) */
static float curve_g(float x, float k)
{
    if (k > -1e-3f && k < 1e-3f) return x;
    return (1.f - ww_exp(-k * x)) / (1.f - ww_exp(-k));
}
static void env_on(ww_env_t *v) { v->a0 = v->st == 0 ? 0.f : v->v; v->st = 1; v->x = 0; }   /* restart from where it is */
static void env_off(ww_env_t *v) { if (v->st != 0 && v->st != 5) { v->st = 5; v->x = 0; v->v0 = v->v; } }
static float env_tick(ww_env_t *v, float dt, float a, float h, float d, float s, float r, float ca, float c)
{
    switch (v->st) {
    case 1: v->x += dt * 1000.f / a; if (v->x >= 1) { v->x = 0; v->v = 1; v->st = h > 0 ? 2 : 3; } else v->v = v->a0 + (1 - v->a0) * curve_g(v->x, ca * 5); break;
    case 2: v->x += dt * 1000.f / h; v->v = 1; if (v->x >= 1) { v->x = 0; v->st = 3; } break;
    case 3: v->x += dt * 1000.f / d; if (v->x >= 1) { v->x = 1; v->st = 4; v->v = s; } else v->v = s + (1 - s) * (1 - curve_g(v->x, -c * 5)); break;
    case 4: v->v = s; break;
    case 5: v->x += dt * 1000.f / r; if (v->x >= 1) { v->v = 0; v->st = 0; } else v->v = v->v0 * (1 - curve_g(v->x, -c * 5)); break;
    default: v->v = 0;
    }
    return v->v;
}

/* ------------------------------------------------------------------ setup */
void ww_init(ww_engine_t *e, float sr)
{
    uint8_t *b = (uint8_t *)e;
    for (unsigned i = 0; i < sizeof *e; i++) b[i] = 0;
    e->sr = sr;
    e->rng = 0x9E3779B9u;
    for (int i = 0; i < WW_NPARAMS; i++) e->p[i] = DEF[i];
    glide_jump(&e->pos, DEF[WW_P_POS]); glide_jump(&e->lvl, DEF[WW_P_LEVEL]); glide_jump(&e->udet, DEF[WW_P_UDET]);
    glide_jump(&e->ublend, DEF[WW_P_UBLEND]); glide_jump(&e->uspread, DEF[WW_P_USPREAD]);
    e->pos_prev = DEF[WW_P_POS];
    ww_table_build(0);
    e->table_have = e->table_want = 0; e->tgain = 32767;
}

void ww_service(ww_engine_t *e)
{
    if (!e->build_ready) return;
    const int want = e->table_want;
    ww_table_build(want);
    e->table_have = want;
    e->build_ready = 0;
}

void ww_set_param(ww_engine_t *e, int id, float v)
{
    if (id < 0 || id >= WW_NPARAMS) return;
    const float blocks = WW_GLIDE_MS * 0.001f * e->sr / WW_BLOCK;
    switch (id) {
    case WW_P_TABLE: { int t = (int)v; if (t < 0) t = 0; if (t >= ww_num_tables) t = ww_num_tables - 1; v = (float)t; e->table_want = t; break; }
    case WW_P_POS: v = ww_clampf(v, 0, 1); glide_set(&e->pos, v, blocks); break;
    case WW_P_LEVEL: v = ww_clampf(v, 0, 1); glide_set(&e->lvl, v, blocks); break;
    case WW_P_UDET: v = ww_clampf(v, 0, 1); glide_set(&e->udet, v, blocks); break;
    case WW_P_UBLEND: v = ww_clampf(v, 0, 1); glide_set(&e->ublend, v, blocks); break;
    case WW_P_USPREAD: v = ww_clampf(v, 0, 1); glide_set(&e->uspread, v, blocks); break;
    case WW_P_UNI: v = ww_clampf((float)(int)v, 1, WW_MAX_UNI); break;
    case WW_P_POLY: v = ww_clampf((float)(int)v, 1, WW_MAX_VOICES); break;
    case WW_P_ATK: v = ww_clampf(v, 0.5f, 10000); break;
    case WW_P_DEC: v = ww_clampf(v, 1, 10000); break;
    case WW_P_REL: v = ww_clampf(v, 1, 15000); break;
    case WW_P_HOLD: v = ww_clampf(v, 0, 2000); break;
    default: break;
    }
    e->p[id] = v;
}
float ww_get_param(const ww_engine_t *e, int id) { return (id >= 0 && id < WW_NPARAMS) ? e->p[id] : 0.f; }
void ww_bend(ww_engine_t *e, float st) { e->bend = st; }

/* the tables' scale back to the plugin's 1.0, the plugin's 0.5 oscillator amp, the master in dB */
static float out_gain(const ww_engine_t *e) { return ww_wt_peak * 0.5f * ww_exp2(e->p[WW_P_MASTER] * (1.f / 6.0206f)); }
static int32_t amp_q29(float amp) { return (int32_t)(ww_clampf(amp, 0, 1.99f) * (float)(Q30 / 2)); }

/* ------------------------------------------------------------------ voices */
static void voice_fade(ww_engine_t *e, ww_voice_t *v)
{
    const float n = WW_FADE_MS * 0.001f * e->sr;
    v->state = 2;
    v->fade_q = Q30;
    v->fade_dq = -(int32_t)((float)Q30 / n) - 1;
}

static int playing(const ww_engine_t *e)
{
    int n = 0;
    for (int i = 0; i < WW_SLOTS; i++) n += e->v[i].state == 1;
    return n;
}
int ww_active_voices(const ww_engine_t *e) { int n = 0; for (int i = 0; i < WW_SLOTS; i++) n += e->v[i].state != 0; return n; }

void ww_note_on(ww_engine_t *e, int note, float vel)
{
    float start = 0;                                   /* a repeated note: the new voice starts where the old one is */
    for (int i = 0; i < WW_SLOTS; i++) {
        ww_voice_t *v = &e->v[i];
        if (v->state == 1 && v->note == note) { start = v->env.v; voice_fade(e, v); }
    }
    while (playing(e) >= (int)e->p[WW_P_POLY]) {       /* steal: released voices first, then the oldest */
        ww_voice_t *old = 0;
        for (int i = 0; i < WW_SLOTS; i++) {
            ww_voice_t *v = &e->v[i];
            if (v->state != 1) continue;
            if (!old || (v->gate < old->gate) || (v->gate == old->gate && v->age < old->age)) old = v;
        }
        if (!old) break;
        voice_fade(e, old);
    }
    ww_voice_t *v = 0;
    for (int i = 0; i < WW_SLOTS && !v; i++) if (e->v[i].state == 0) v = &e->v[i];
    if (!v) {                                          /* every slot busy fading: take the quietest fade */
        for (int i = 0; i < WW_SLOTS; i++) if (e->v[i].state == 2 && (!v || e->v[i].fade_q < v->fade_q)) v = &e->v[i];
        if (!v) return;
    }
    v->state = 1; v->note = note; v->gate = 1; v->vel = vel; v->age = ++e->clock;
    v->env.st = 0; v->env.v = start; v->env.x = 0;
    env_on(&v->env);
    if (start > 0) { v->env.a0 = start; }
    const float vs = e->p[WW_P_VELSENS];
    v->env_q = amp_q29(start * ((1 - vs) + vs * vel) * e->lvl.cur * out_gain(e));
    v->env_dq = 0; v->fade_q = Q30; v->fade_dq = 0;
    v->hp_z[0] = v->hp_z[1] = v->hp_z[2] = v->hp_z[3] = 0;
    const float rnd = e->p[WW_P_RND];
    for (int u = 0; u < WW_MAX_UNI; u++) v->ph[u] = (uint32_t)((float)(rnd32(e) >> 8) * rnd) << 8;
}

void ww_note_off(ww_engine_t *e, int note)
{
    for (int i = 0; i < WW_SLOTS; i++) {
        ww_voice_t *v = &e->v[i];
        if (v->state == 1 && v->note == note && v->gate) { v->gate = 0; env_off(&v->env); }
    }
}
void ww_all_off(ww_engine_t *e) { for (int i = 0; i < WW_SLOTS; i++) if (e->v[i].state == 1) voice_fade(e, &e->v[i]); }

/* unison: pitch offsets, gains and pans (the plugin's Voice.h, per voice and per block) */
static void voice_unison(ww_engine_t *e, ww_voice_t *v, float base, float ud, float ub, float usp)
{
    static const int sm3[8] = {0, -12, 12, 0, 12, -12, 0, 12}, sm4[8] = {0, 7, 12, 0, 7, 12, 0, 7}, sm5[8] = {0, 3, 7, 12, 0, 3, 7, 12};
    const int nu = (int)e->p[WW_P_UNI], us = (int)e->p[WW_P_UMODE];
    const float maxc = ww_pow(ud, 1.6f) * 120.f;
    float gg[WW_MAX_UNI], pl[WW_MAX_UNI], gsum = 0, fmax = 0;
    for (int u = 0; u < nu; u++) {
        const float xx = nu > 1 ? ((float)u / (nu - 1)) * 2 - 1 : 0;
        float cents = 0, semi = 0, gain = 1;
        if (us == 0) cents = xx * maxc;
        else if (us == 1) { const float ax = xx < 0 ? -xx : xx; cents = (xx > 0 ? 1 : xx < 0 ? -1 : 0) * ww_pow(ax, 1.35f) * maxc; gain = ax > .01f ? .15f + .85f * ub : 1; }
        else if (us == 2) {
            if (u > 0 && nu > 1) {
                const float sx = nu > 2 ? (u - 1.f) / (nu - 2) * 5 : 2.5f; int i = (int)sx; if (i > 4) i = 4;
                const float f = sx - i, off = JPOFF[i] + (JPOFF[i + 1] - JPOFF[i]) * f;
                float r = 1 + jp_curve(ud) * off; if (r < .5f) r = .5f;
                cents = 1200.f * ww_log2(r); gain = jp_side(ub) / jp_cen(ub);
            }
        }
        else if (us == 3) { semi = (float)sm3[u & 7]; cents = (u % 2 ? -1 : 1) * maxc * .12f; }
        else if (us == 4) { semi = (float)sm4[u & 7]; cents = (u % 2 ? -1 : 1) * maxc * .12f; }
        else { semi = (float)sm5[u & 7]; cents = (u % 2 ? -1 : 1) * maxc * .12f; }
        const float f = ww_mtof(base + semi + cents * .01f);
        if (f > fmax) fmax = f;
        float inc = f / e->sr; if (inc > 0.49f) inc = 0.49f;
        v->inc[u] = (uint32_t)(inc * 4294967296.0f);
        gg[u] = gain; gsum += gain * gain;
        const float xp = us == 2 ? (u == 0 || nu < 2 ? 0 : (nu > 2 ? ((u - 1.f) / (nu - 2)) * 2 - 1 : 0)) : xx;
        pl[u] = ww_clampf(.5f + (ww_clampf(xp * usp, -1, 1) * .5f) * 0.999f, 0, 1);
    }
    const float nrm = 1.f / (gsum > 0 ? ww_exp2(0.5f * ww_log2(gsum)) : 1.f);
    for (int u = 0; u < nu; u++) {
        const float a = pl[u] * 1.5707963268f;
        v->gl[u] = (int16_t)(ww_cos_q(a) * gg[u] * nrm * 32767.f);
        v->gr[u] = (int16_t)(ww_sin_q(a) * gg[u] * nrm * 32767.f);
    }
    v->nu = nu;
    /* the table level: the plugin keeps harmonics under Nyquist for the fastest unison voice */
    const float maxh = e->sr * 0.5f / (fmax > 1 ? fmax : 1);
    int lev = 0;
    while (lev < WW_NLEV - 1 && (float)(256 >> lev) > maxh) lev++;
    v->level = lev;
}

/* ------------------------------------------------------------------ render */
void ww_render(ww_engine_t *e, int32_t *outL, int32_t *outR, int n)
{
    const float dt = WW_BLOCK / e->sr;
    const float og = out_gain(e);
    for (int s0 = 0; s0 < n; s0 += WW_BLOCK) {
        int32_t *L = outL + s0, *R = outR + s0;
        for (int i = 0; i < WW_BLOCK; i++) L[i] = R[i] = 0;
        /* knob glides: each moves from where it was to where it is at the block's end, per sample */
        const float pos0 = e->pos_prev, pos1 = glide_tick(&e->pos);
        const float lvl1 = glide_tick(&e->lvl), ud = glide_tick(&e->udet), ub = glide_tick(&e->ublend), usp = glide_tick(&e->uspread);
        e->pos_prev = pos1;
        /* the frame pair (the plugin's f0, f0 + 1) at the block's start and end; the crossfade moves per sample */
        const float fi0 = pos0 * (WW_FRAMES - 1), fi1 = pos1 * (WW_FRAMES - 1);
        int f1 = (int)fi1; if (f1 > WW_FRAMES - 2) f1 = WW_FRAMES - 2;
        int32_t w1 = (int32_t)((fi1 - f1) * 32767.f), w0 = (int32_t)((fi0 - f1) * 32767.f);
        if (w0 < 0 || w0 > 32767) w0 = w1;                 /* crossing a frame: the frames are equal there, no jump */
        const int32_t dw = (w1 - w0) / WW_BLOCK;
        const int16_t *fr0 = ww_ram + (uint32_t)f1 * WW_FRAME_STRIDE, *fr1 = fr0 + WW_FRAME_STRIDE;
        /* a table change: fade out over WW_FADE_MS, wait for ww_service, fade back in */
        const int32_t tstep = (int32_t)(32767.f / (WW_FADE_MS * 0.001f * e->sr)) + 1;
        if (e->table_want != e->table_have && !e->build_ready) { e->tgain_dq = -tstep; if (e->tgain <= 0) { e->tgain = 0; e->build_ready = 1; } }
        else if (e->table_want == e->table_have) e->tgain_dq = tstep;
        else e->tgain_dq = 0;
        const float base_pitch = e->p[WW_P_OCT] * 12 + e->p[WW_P_SEMI] + e->p[WW_P_FINE] * .01f + e->bend;
        const float vs = e->p[WW_P_VELSENS];

        for (int vi = 0; vi < WW_SLOTS; vi++) {
            ww_voice_t *v = &e->v[vi];
            if (!v->state) continue;
            voice_unison(e, v, v->note + base_pitch, ud, ub, usp);
            /* amp: the envelope at the block's end, times velocity and level; reached sample by sample */
            const float ev = env_tick(&v->env, dt, e->p[WW_P_ATK], e->p[WW_P_HOLD], e->p[WW_P_DEC], e->p[WW_P_SUS],
                                      e->p[WW_P_REL], e->p[WW_P_ACURVE], e->p[WW_P_CURVE]);
            const int32_t target = amp_q29(ev * ((1 - vs) + vs * v->vel) * lvl1 * og);   /* Q29: headroom to 2 */
            v->env_dq = (target - v->env_q) / WW_BLOCK;
            const int lev = v->level, size = ww_lev_size[lev];
            int bits = 0; while ((1 << bits) < size) bits++;
            const int sh = 32 - bits, fsh = 17 - bits;           /* index and Q15 fraction from the phase */
            const int16_t *A = fr0 + ww_lev_off[lev], *B = fr1 + ww_lev_off[lev];
            const int nu = v->nu;
            int32_t envq = v->env_q, fadeq = v->fade_q, w = w0;
            const int fading = v->state == 2;
            const int jp = (int)e->p[WW_P_UMODE] == 2 && nu > 1;
            float jg = 0, jdn = 0;
            if (jp) {                                             /* JP Super's 2-pole high-pass at the note (the plugin's c.jg) */
                float fh = ww_mtof(v->note + base_pitch); if (fh > .45f * e->sr) fh = .45f * e->sr;
                const float x = 3.14159265f * fh / e->sr; jg = x + x * x * x / 3 + 2 * x * x * x * x * x / 15;   /* tan, x < 1.42 */
                jdn = 1.f / (1 + 1.41421356f * jg + jg * jg);
            }
            for (int i = 0; i < WW_BLOCK; i++) {
                int32_t sl = 0, sr = 0;
                for (int u = 0; u < nu; u++) {
                    const uint32_t p = v->ph[u] += v->inc[u];
                    const uint32_t ix = p >> sh;
                    const int32_t t = (int32_t)((p >> fsh) & 0x7FFF) >> 2;        /* Q13 */
                    /* the four neighbours, each crossfaded between the keyframes, at half scale (headroom) */
                    const int16_t *pa = A + ix, *pb = B + ix;
                    const int32_t xm = (pa[-1] + (((pb[-1] - pa[-1]) * w) >> 15)) >> 1;
                    const int32_t x0 = (pa[0] + (((pb[0] - pa[0]) * w) >> 15)) >> 1;
                    const int32_t x1 = (pa[1] + (((pb[1] - pa[1]) * w) >> 15)) >> 1;
                    const int32_t x2 = (pa[2] + (((pb[2] - pa[2]) * w) >> 15)) >> 1;
                    /* 4-point Hermite: far fewer image tones than a straight line between two samples */
                    const int32_t c1 = (x1 - xm) >> 1;
                    const int32_t c2 = xm - ((5 * x0) >> 1) + 2 * x1 - (x2 >> 1);
                    const int32_t c3 = ((x2 - xm) >> 1) + ((3 * (x0 - x1)) >> 1);
                    const int32_t y = (x0 + ((((((c3 * t) >> 13) + c2) * t >> 13) + c1) * t >> 13)) << 1;
                    sl += (y * v->gl[u]) >> 15;
                    sr += (y * v->gr[u]) >> 15;
                }
                if (jp) {
                    float *z = v->hp_z;
                    float hp = ((float)sl - (1.41421356f + jg) * z[0] - z[1]) * jdn, bp = jg * hp + z[0];
                    z[0] = jg * hp + bp; z[1] += 2 * jg * bp; sl = (int32_t)hp;
                    hp = ((float)sr - (1.41421356f + jg) * z[2] - z[3]) * jdn; bp = jg * hp + z[2];
                    z[2] = jg * hp + bp; z[3] += 2 * jg * bp; sr = (int32_t)hp;
                }
                envq += v->env_dq;
                int32_t g = envq >> 16;                          /* Q13 (headroom to 2): keeps every product inside 32 bits */
                if (fading) { fadeq += v->fade_dq; if (fadeq < 0) fadeq = 0; g = (g * (fadeq >> 16)) >> 14; }
                L[i] += (sl * g) >> 13;
                R[i] += (sr * g) >> 13;
                w += dw;
            }
            v->env_q = target;                                   /* exact at the block's end */
            (void)0;
            v->fade_q = fadeq;
            if ((fading && fadeq <= 0) || (v->env.st == 0 && !fading && ev <= 0)) v->state = 0;
        }
        if (e->tgain_dq || e->tgain < 32767) {
            int32_t g = e->tgain;
            for (int i = 0; i < WW_BLOCK; i++) {
                g += e->tgain_dq; if (g < 0) g = 0; if (g > 32767) g = 32767;
                L[i] = (L[i] >> 2) * g >> 13; R[i] = (R[i] >> 2) * g >> 13;
            }
            e->tgain = g;
            if (e->build_ready) for (int i = 0; i < WW_BLOCK; i++) L[i] = R[i] = 0;
        }
    }
}
