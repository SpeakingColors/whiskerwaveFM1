/* WhiskerWave FM1 factory presets (generated table: build/gen/ww_presets_gen.c, source presets/presets.json). */
#ifndef WW_PRESETS_H
#define WW_PRESETS_H
#include "ww_engine.h"

typedef struct { int id; float v; } ww_pv_t;
typedef struct { const char *name, *cat; int n; const ww_pv_t *v; } ww_preset_t;

extern const int ww_num_presets;
extern const ww_preset_t ww_presets[];

/* every parameter to its default, then the preset's values; the voices keep playing (smoothed by the knob glides) */
static inline void ww_load_preset(ww_engine_t *e, int i)
{
    if (i < 0 || i >= ww_num_presets) return;
    ww_reset_params(e);
    for (int k = 0; k < ww_presets[i].n; k++) ww_set_param(e, ww_presets[i].v[k].id, ww_presets[i].v[k].v);
}
#endif
