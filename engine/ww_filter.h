/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 voice filter: 15 models from the WhiskerWave plugin (src/Filters.h), stereo, float.
 * Coefficients move per sample from one block to the next (no zipper steps). */
#ifndef WW_FILTER_H
#define WW_FILTER_H

#define WW_NFILT 16
extern const char *const ww_filter_names[WW_NFILT];

typedef struct { float s[4]; } ww_bq_state_t;
typedef struct { float b0, b1, b2, a1, a2; } ww_bq_t;

typedef struct {
    int type;                        /* our index 0..15 */
    int pt;                          /* the plugin's type number */
    float sr;
    float s[2][24];                  /* filter state per channel */
    float c[16], c_to[16], dc[16];   /* SVF coefficients (4 stages x a1 a2 a3 k), ramped */
    float sc[8], sc_to[8], dsc[8];   /* gg kfb res sh fg rate mix dg, ramped */
    float ap[8], ap_to[8], dap[8];   /* phaser allpass coefficients, ramped */
    int n, djm, ramp, fresh;
    int nc, nap;                     /* how many of c and ap this model uses (only those are ramped) */
    float r[3];
    /* 2x oversampled pre-drive (the plugin's OS2) */
    ww_bq_t up1, up2;
    float os_s[2][4][2];
} ww_filter_t;

void ww_filter_reset(ww_filter_t *f);
/* sets the target for the next WW_BLOCK samples (cutoff in Hz, res/drive/shape 0..1) */
void ww_filter_set(ww_filter_t *f, int type, float cutoff, float res, float drive, float shape, float sr);
void ww_filter_proc(ww_filter_t *f, float *l, float *r);

static inline float ww_fast_tanh(float x)
{
    if (x > 3.f) return 1.f;
    if (x < -3.f) return -1.f;
    const float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

#endif
