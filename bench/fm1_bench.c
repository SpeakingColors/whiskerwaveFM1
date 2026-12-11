/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 on the FM-1's CPU, in fm1-emu: renders BLOCKS blocks of one scenario and stops.
 * Two runs with different BLOCKS give the cost of a block, without the set-up (bench/run_bench.sh). */
#include <stdint.h>
#include "ww_engine.h"
#include "ww_presets.h"

#ifndef SCEN
#define SCEN 1
#endif
#ifndef BLOCKS
#define BLOCKS 8
#endif

extern uint32_t __data_start[], __data_end[], __data_load[], __bss_start[], __bss_end[];
static ww_engine_t E;
static float L[WW_BLOCK], R[WW_BLOCK];
volatile float sink;

static void set(int id, float v) { ww_set_param(&E, id, v); }
static void fx_all(void)
{
    set(WW_P_LOWCUT, 40); set(WW_P_EQLO, 2); set(WW_P_EQMID, -2); set(WW_P_EQHI, 2); set(WW_P_DRV, .3f); set(WW_P_CHMIX, .3f);
    set(WW_P_DLMIX, .25f); set(WW_P_RVMIX, .25f); set(WW_P_DSAMT, .4f); set(WW_P_OPTO, 1); set(WW_P_OTT, .4f); set(WW_P_MB, 1);
    set(WW_P_MONOB, 120); set(WW_P_WIDTH, 1.2f); set(WW_P_CLIP, .5f);
}
static void notes(int n) { for (int i = 0; i < n; i++) ww_note_on(&E, 48 + i * 3, .9f); }

void bench_main(void)
{
    for (uint32_t *d = __data_start, *s = __data_load; d < __data_end;) *d++ = *s++;
    for (uint32_t *b = __bss_start; b < __bss_end;) *b++ = 0;
    ww_init(&E, 44117.647f);
#if SCEN == 0
    /* idle: no notes, no FX */
#elif SCEN == 1
    notes(1);
#elif SCEN == 2
    set(WW_P_UNI, 16); notes(1);
#elif SCEN == 3
    notes(8);
#elif SCEN == 4
    set(WW_P_UNI, 8); notes(8);
#elif SCEN == 5
    set(WW_P_UNI, 16); set(WW_P_BON, 1); set(WW_P_BUNI, 8); notes(4);
#elif SCEN == 6
    set(WW_P_UNI, 8); set(WW_P_FTYPE, 2); set(WW_P_CUT, 2000); set(WW_P_RES, .3f); notes(8);
#elif SCEN == 7
    fx_all(); notes(1);
#elif SCEN == 8
    set(WW_P_UNI, 8); set(WW_P_BON, 1); set(WW_P_BUNI, 4); set(WW_P_FTYPE, 7); set(WW_P_CUT, 2000); fx_all(); notes(8);
#elif SCEN >= 10 && SCEN <= 19
    /* one FX at a time on one plain note */
    static const int id[10] = {WW_P_EQLO, WW_P_DRV, WW_P_CHMIX, WW_P_DLMIX, WW_P_RVMIX, WW_P_DSAMT, WW_P_OPTO, WW_P_OTT, WW_P_MB, WW_P_CLIP};
    static const float v[10] = {3, .3f, .3f, .3f, .3f, .4f, 1, .4f, 1, .5f};
    set(id[SCEN - 10], v[SCEN - 10]); notes(1);
#elif SCEN == 20
    /* the table build itself (a table change): BLOCKS builds */
    for (int i = 0; i < BLOCKS; i++) ww_table_build(i % 28);
#elif SCEN == 21
    for (int i = 0; i < BLOCKS; i++) ww_frame_build(i % 28, .5f, i & 1);
#endif
#if SCEN < 20
    for (int b = 0; b < 40; b++) { ww_render_f(&E, L, R, WW_BLOCK); ww_service(&E); }   /* settle */
    for (int b = 0; b < BLOCKS; b++) { ww_render_f(&E, L, R, WW_BLOCK); ww_service(&E); }
#endif
    sink = L[0] + R[0];
    ((void (*)(void))0x0F000000u)();             /* nothing there: the emulator stops and reports */
}
