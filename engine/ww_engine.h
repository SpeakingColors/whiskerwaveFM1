/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 engine: the WhiskerWave plugin's wavetable voice, made to fit the M-VAVE FM-1.
 *
 * Plain C99, no malloc, no libm. The same files build for the FM-1, the host tests and the web
 * test page. Control-rate work (pitch, unison, envelopes, LFOs, matrix, filter set-up) runs once a
 * block of WW_BLOCK samples; values that change move per sample inside a block. The table read is
 * integer (4-point Hermite on Q15 tables); everything after it is float.
 *
 * Smoothness rules (topics/synth-smoothness, every one of them here):
 *   - envelopes restart from their current level (a repeated note starts where the old one is);
 *   - a stolen or repeated voice fades out over WW_FADE_MS on a spare slot, never cut;
 *   - knob moves glide over WW_GLIDE_MS; bend, mod wheel and pressure over WW_WHEEL_MS;
 *   - envelope, knob, matrix and filter values move per sample inside a block, never in steps. */
#ifndef WW_ENGINE_H
#define WW_ENGINE_H
#include <stdint.h>
#include "ww_params.h"
#include "ww_filter.h"

#define WW_BLOCK 32
#define WW_MAX_VOICES 8              /* notes at once (the Voices setting can lower it) */
#define WW_SLOTS (WW_MAX_VOICES + 4) /* spare slots for voices fading out */
#define WW_MAX_UNI 16                /* unison voices of oscillator A per note */
#define WW_MAX_UNIB 8                /* unison voices of oscillator B per note */
#define WW_MAX_OSC (WW_MAX_UNI + WW_MAX_UNIB)
/* the CPU budget, in the FM-1's instructions per sample (measured in fm1-emu with the device compiler, bench/):
 * 8,160 cycles a sample at 360 MHz; the engine keeps to WW_CPU_BUDGET so the screen, keys and MIDI have the rest */
#ifndef WW_CPU_BUDGET
#define WW_CPU_BUDGET 6000
#endif
#define WW_COST_IDLE 900             /* the engine with nothing playing */
#define WW_COST_NOTE 92              /* a note's envelopes, modulation, amp */
#define WW_COST_FILT 171             /* its filter */
#define WW_COST_OSC 83               /* an oscillator voice read linearly */
#define WW_COST_OSC_HQ 114           /* an oscillator voice read with Hermite (the first two of each layer) */
#define WW_FADE_MS 6.f
#define WW_GLIDE_MS 15.f
#define WW_WHEEL_MS 8.f
#define WW_NMOD 6

typedef struct { float cur, target, step; int left; } ww_glide_t;

typedef struct {
    int st;                          /* 0 off, 1 attack, 2 hold, 3 decay, 4 sustain, 5 release */
    float v, x, v0, a0;
} ww_env_t;

typedef struct { float ph, a, b, out, fade; uint32_t seed; } ww_lfo_t;

typedef struct {
    int state;                       /* 0 free, 1 playing, 2 fading out */
    int note, gate;
    uint32_t age;
    float vel, rnd;                  /* velocity 0..1, a random value fixed at note on (-1..1) */
    float pitch, pitch_to;           /* the note's pitch in semitones, gliding to pitch_to */
    ww_env_t env, env2;
    ww_lfo_t lfo[2];
    float lrate[2];                  /* LFO rate modulation from the matrix (last block), octaves / 3 */
    float amp, fade, fade_step;      /* this block's start values; reached per sample */
    float pos;                       /* wave position at the last block's end (with modulation) */
    float pan;
    uint32_t ph[WW_MAX_OSC], inc[WW_MAX_OSC];      /* A's unison voices first, then B's */
    uint32_t sph[WW_MAX_OSC], sinc[WW_MAX_OSC];   /* sync: the slave phases */
    float gl[WW_MAX_OSC], gr[WW_MAX_OSC];
    float wx[WW_MAX_OSC], pend[WW_MAX_OSC];       /* warp: ADAA input memory; sync: the held sample */
    uint32_t subph;
    float sub_amp;
    int nu, nb, level, levelb;       /* this block's voices of A and B, their table levels */
    int capa, capb;                  /* the most voices this note may use (the CPU budget, set at note on) */
    float dive_ms;                   /* time since note on, for the pitch dive */
    uint32_t nseed;                  /* noise */
    float nz_x[2], nz_y[2];
    float warp;                      /* this block's warp amount */
    float hp_z[4];                   /* JP Super's high-pass */
    ww_filter_t filt;
} ww_voice_t;

typedef struct {
    int held[16], nheld;             /* keys held, in the order played */
    int step, oct, note, gate_open;
    float phase;                     /* beats into the current step */
    uint32_t rng;
} ww_arp_t;

#ifndef WW_FX_T_DEFINED
#define WW_FX_T_DEFINED
typedef struct ww_fx_s ww_fx_t;
#endif

typedef struct {
    float sr;
    float p[WW_NPARAMS];
    ww_glide_t gl[WW_NPARAMS];       /* the gliding parameters (ww_param_info[].glide) */
    ww_glide_t bend, wheel, pressure;
    ww_voice_t v[WW_SLOTS];
    uint32_t clock, rng;
    int table_have, table_want, build_ready;   /* a table change: fade out, ww_service builds it, fade in */
    float tgain;                     /* the output's fade for table changes */
    int b_tab[2]; float b_pos[2];    /* oscillator B: what each of its two frame buffers holds */
    int b_side; float b_w;           /* the buffer B fades to, and how far it is (0 = buffer 0, 1 = buffer 1) */
    ww_lfo_t glfo[2];                /* the free-running LFOs (when a LFO does not restart per note) */
    int mono_stack[16], nmono;       /* mono and legato: keys held, last played on top */
    int keys_down[16], nkeys;        /* keys the player holds (for the arp's latch) */
    ww_arp_t arp;
    float last_pitch;                /* for glide in poly mode */
    ww_fx_t *fx;
    float bufL[WW_BLOCK], bufR[WW_BLOCK];
} ww_engine_t;

void ww_init(ww_engine_t *e, float sample_rate);
void ww_reset_params(ww_engine_t *e);              /* every parameter back to its default */
void ww_set_param(ww_engine_t *e, int id, float value);
float ww_get_param(const ww_engine_t *e, int id);
int ww_param_by_key(const char *key);
void ww_note_on(ww_engine_t *e, int note, float velocity);   /* velocity 0..1 */
void ww_note_off(ww_engine_t *e, int note);
void ww_all_off(ww_engine_t *e);
void ww_bend(ww_engine_t *e, float amount);        /* -1..1, times the bend range */
void ww_mod_wheel(ww_engine_t *e, float amount);   /* 0..1 */
void ww_pressure(ww_engine_t *e, float amount);    /* 0..1 */
/* n samples (a multiple of WW_BLOCK) of stereo, Q15 in int32 (32767 = full scale) */
void ww_render(ww_engine_t *e, int32_t *left, int32_t *right, int n);
/* the same as float, -1..1 */
void ww_render_f(ww_engine_t *e, float *left, float *right, int n);
int ww_active_voices(const ww_engine_t *e);
int ww_cpu_estimate(const ww_engine_t *e);   /* the engine's cost now, in device instructions per sample (WW_CPU_BUDGET) */
/* call from the main loop (not the audio interrupt): builds a newly chosen table once the sound has faded */
void ww_service(ww_engine_t *e);

#endif
