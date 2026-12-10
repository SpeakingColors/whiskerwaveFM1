/* wasm wrapper for the web test page: one engine, float buffers the page reads */
#include "ww_engine.h"
#include "ww_presets.h"
#include "ww_params.h"
#include "ww_tables.h"
static ww_engine_t E;
static float OL[128], OR[128];
float *wa_left(void) { return OL; }
float *wa_right(void) { return OR; }
void wa_init(float sr) { ww_init(&E, sr); }
void wa_set(int id, float v) { ww_set_param(&E, id, v); }
float wa_get(int id) { return E.p[id]; }
void wa_on(int n, float vel) { ww_note_on(&E, n, vel); }
void wa_off(int n) { ww_note_off(&E, n); }
void wa_bend(float b) { ww_bend(&E, b); }
void wa_wheel(float w) { ww_mod_wheel(&E, w); }
void wa_preset(int i) { ww_load_preset(&E, i); }
int wa_npresets(void) { return ww_num_presets; }
const char *wa_preset_name(int i) { return ww_presets[i].name; }
const char *wa_preset_cat(int i) { return ww_presets[i].cat; }
int wa_nparams(void) { return WW_NPARAMS; }
const char *wa_pkey(int i) { return ww_param_info[i].key; }
const char *wa_pname(int i) { return ww_param_info[i].name; }
float wa_pmin(int i) { return ww_param_info[i].lo; }
float wa_pmax(int i) { return ww_param_info[i].hi; }
float wa_pdef(int i) { return ww_param_info[i].def; }
float wa_pstep(int i) { return ww_param_info[i].step; }
int wa_ntables(void) { return ww_num_tables; }
const char *wa_tname(int i) { return ww_tables[i].name; }
void wa_render(void) { for (int o = 0; o < 128; o += WW_BLOCK) ww_render_f(&E, OL + o, OR + o, WW_BLOCK); ww_service(&E); }
