/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 wavetables.
 *
 * In flash (build/gen/ww_tables_gen.c, made by tools/make_tables.py): each table is nkeys stored frames
 * of the plugin's 32 (key[] holds their frame numbers), each as harmonics 1..WW_NH in int16 (real,
 * imaginary). The frames between two keys are their crossfade, as the plugin's morph is.
 *
 * In RAM (engine/ww_build.c): the chosen table, all 32 frames, each at WW_NLEV band-limited levels.
 * Level l keeps harmonics up to 256 >> l in ww_lev_size[l] samples (4 per cycle of the top harmonic at
 * level 0, 8 at levels 1 and 2, 16 above: tools/compare notes in docs/ENGINE.md), with guard samples for the 4-point read: the cycle's last sample just
 * before it, its first two just after. */
#ifndef WW_TABLES_H
#define WW_TABLES_H
#include <stdint.h>

#define WW_NH 256                    /* harmonics per stored frame */
#define WW_NLEV 9
#define WW_MAXKEYS 32
#define WW_FRAMES 32                 /* the plugin's frames per table: position 0..1 spans them */
#define WW_LEV_CAP 1024              /* the largest level, in samples */
#define WW_FRAME_STRIDE (1024 * 2 + 512 * 2 + 256 + 128 + 64 + 32 + 16 + WW_NLEV * 3)   /* 3595 */
#define WW_RAM_SAMPLES (WW_FRAMES * WW_FRAME_STRIDE)

typedef struct {
    const char *name;
    uint8_t nkeys, taper;            /* taper: the plugin's cosine roll-off at each level's top (FM and Bell tables) */
    uint8_t key[WW_MAXKEYS];
    uint32_t off;                    /* the first stored frame in ww_spec */
} ww_table_t;

extern const float ww_spec_scale, ww_wt_peak;
extern const int ww_num_tables;
extern const int16_t ww_spec[];
extern const ww_table_t ww_tables[];

extern const uint16_t ww_lev_size[WW_NLEV], ww_lev_off[WW_NLEV];
extern int16_t ww_ram[WW_RAM_SAMPLES];

/* builds table t into ww_ram (all 32 frames, every level): a few ms of float work, off the audio path */
void ww_table_build(int t);

/* oscillator B: one frame of table t at position pos (0..1), every level, into one of two buffers (they crossfade) */
extern int16_t ww_bram[2][WW_FRAME_STRIDE];
void ww_frame_build(int t, float pos, int side);

#endif
