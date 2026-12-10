/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 engine: the WhiskerWave plugin's wavetable voice, made to fit the M-VAVE FM-1.
 *
 * Plain C99, no malloc, no libm. The same file builds for the FM-1, the host tests and the web
 * test page. Control-rate work (pitch, unison, envelopes, table level) runs once a block of
 * WW_BLOCK samples in float; the audio loop is integer: Q15 samples, 32-bit phases.
 *
 * Smoothness rules (topics/synth-smoothness, every one of them here):
 *   - envelopes restart from their current level (a repeated note starts where the old one is);
 *   - a stolen or repeated voice fades out over WW_FADE_MS on a spare slot, never cut;
 *   - knob moves glide over WW_GLIDE_MS;
 *   - envelope and knob values move per sample inside a block (linear), never in steps. */
#ifndef WW_ENGINE_H
#define WW_ENGINE_H
#include <stdint.h>

#define WW_BLOCK 32
#define WW_MAX_VOICES 8              /* notes at once (the poly setting can lower it) */
#define WW_SLOTS (WW_MAX_VOICES + 4) /* spare slots for voices fading out */
#define WW_MAX_UNI 8                 /* unison voices per note */
#define WW_FADE_MS 6.f
#define WW_GLIDE_MS 15.f

enum {
    WW_P_TABLE,      /* 0 .. ww_num_tables - 1 */
    WW_P_POS,        /* wave position 0..1 (glides) */
    WW_P_OCT, WW_P_SEMI, WW_P_FINE,          /* octaves, semitones, cents */
    WW_P_LEVEL,      /* oscillator level 0..1 (glides), the plugin's a.lvl */
    WW_P_RND,        /* random start phase 0..1 */
    WW_P_UNI,        /* unison voices 1..WW_MAX_UNI */
    WW_P_UDET,       /* unison detune 0..1 (glides) */
    WW_P_UMODE,      /* 0 Classic, 1 Supersaw, 2 JP Super, 3 Octaves, 4 Power, 5 Minor */
    WW_P_UBLEND,     /* centre against sides 0..1 (glides) */
    WW_P_USPREAD,    /* stereo spread 0..1 (glides) */
    WW_P_ATK, WW_P_HOLD, WW_P_DEC, WW_P_SUS, WW_P_REL,   /* amp envelope, ms and 0..1 */
    WW_P_ACURVE, WW_P_CURVE,                             /* attack curve, decay / release curve, -1..1 */
    WW_P_VELSENS,    /* 0..1 */
    WW_P_POLY,       /* 1..WW_MAX_VOICES */
    WW_P_MASTER,     /* dB, the plugin's master (default -6) */
    WW_NPARAMS
};

typedef struct { float cur, target, step; int left; } ww_glide_t;

typedef struct {
    int st;                          /* 0 off, 1 attack, 2 hold, 3 decay, 4 sustain, 5 release */
    float v, x, v0, a0;
} ww_env_t;

typedef struct {
    int state;                       /* 0 free, 1 playing, 2 fading out */
    int note, gate;
    uint32_t age;
    float vel;
    ww_env_t env;
    int32_t env_q, env_dq;           /* amp (env x velocity), Q30, and its per-sample step */
    int32_t fade_q, fade_dq;         /* the fade-out gain, Q30 */
    uint32_t ph[WW_MAX_UNI], inc[WW_MAX_UNI];
    int16_t gl[WW_MAX_UNI], gr[WW_MAX_UNI];
    int nu;
    int level;                       /* the table level this block */
    float hp_z[4];                   /* JP Super's high-pass (per voice, L R) */
} ww_voice_t;

typedef struct {
    float sr;
    float p[WW_NPARAMS];
    ww_glide_t pos, lvl, udet, ublend, uspread;
    ww_voice_t v[WW_SLOTS];
    uint32_t clock, rng;
    float pos_prev;                  /* the position at the last block's end */
    int table_have, table_want, build_ready;   /* a table change: fade out, ww_service builds it, fade in */
    int32_t tgain, tgain_dq;         /* the output's fade for table changes, Q15 */
    float bend;                      /* semitones */
} ww_engine_t;

void ww_init(ww_engine_t *e, float sample_rate);
void ww_set_param(ww_engine_t *e, int id, float value);
float ww_get_param(const ww_engine_t *e, int id);
void ww_note_on(ww_engine_t *e, int note, float velocity);   /* velocity 0..1 */
void ww_note_off(ww_engine_t *e, int note);
void ww_all_off(ww_engine_t *e);
void ww_bend(ww_engine_t *e, float semitones);
/* n samples (a multiple of WW_BLOCK) of stereo, Q15 in int32 (32767 = full scale), added to nothing: written */
void ww_render(ww_engine_t *e, int32_t *left, int32_t *right, int n);
int ww_active_voices(const ww_engine_t *e);
/* call from the main loop (not the audio interrupt): builds a newly chosen table once the sound has faded */
void ww_service(ww_engine_t *e);

#endif
