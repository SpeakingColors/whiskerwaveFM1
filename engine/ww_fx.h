/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 FX chain, in this order (spec v0.4):
 *  1 low cut and EQ   2 drive   3 chorus   4 synced delay   5 reverb   6 disperser
 *  7 opto leveller    8 OTT squeeze   9 multiband compressor and limiter (Trance Master 2)
 * 10 output: mono bass, width, DC blocker, soft clipper, master, lookahead limiter at the ceiling.
 * Stereo float, one block (WW_BLOCK) at a time. Long buffers are int16 to fit the FM-1's RAM:
 * see WW_FX_RAM_BYTES. */
#ifndef WW_FX_H
#define WW_FX_H
#include <stdint.h>

struct ww_engine_s;
#ifndef WW_FX_T_DEFINED
#define WW_FX_T_DEFINED
typedef struct ww_fx_s ww_fx_t;
#endif

#define WW_DELAY_MAX 16548           /* 0.75 s at half the rate (the delay runs at 22 kHz, echoes to 9.5 kHz), per channel */
#define WW_CHORUS_LEN 1024
#define WW_PRE_LEN 4416              /* 100 ms of reverb pre-delay */
#define WW_RV_LINES 8
#define WW_RV_TOTAL 17600            /* all eight reverb lines together */
#define WW_LIM_LA 64                 /* limiter look-ahead, samples (1.45 ms) */

ww_fx_t *ww_fx_instance(void);
void ww_fx_init(ww_fx_t *fx, float sr);
void ww_fx_process(ww_fx_t *fx, const void *engine, float *L, float *R);
unsigned ww_fx_ram_bytes(void);
/* meters for the screen and the test page: gain reduction in dB of opto, OTT (3 bands), MB (4 bands), limiter */
void ww_fx_meters(const ww_fx_t *fx, float *opto, float *ott3, float *mb4, float *lim);

#endif
