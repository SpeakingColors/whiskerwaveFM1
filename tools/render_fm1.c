/* Renders a WhiskerWave FM1 preset (by name, from the built bank) or a preset given as KEY=VALUE pairs over Init, with the
 * same note patterns as tools/render_plugin_preset.js, to raw float32 stereo at 44.1 kHz.
 * usage: render_fm1 "<preset name>|-" <pattern> <out.f32> [KEY=VALUE ...] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ww_engine.h"
#include "ww_presets.h"
static ww_engine_t E;
int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage\n"); return 2; }
    const float SR = 44100.f;
    ww_init(&E, SR);
    if (strcmp(argv[1], "-")) { int i = 0; for (; i < ww_num_presets; i++) if (!strcmp(ww_presets[i].name, argv[1])) break; if (i == ww_num_presets) { fprintf(stderr, "no preset %s\n", argv[1]); return 1; } ww_load_preset(&E, i); }
    for (int a = 4; a < argc; a++) { char k[32]; float v; if (sscanf(argv[a], "%31[^=]=%f", k, &v) == 2) { int id = ww_param_by_key(k); if (id < 0) { fprintf(stderr, "no key %s\n", k); return 1; } ww_set_param(&E, id, v); } }
    float l[WW_BLOCK], r[WW_BLOCK];
    for (int k = 0; k < 300; k++) { ww_render_f(&E, l, r, WW_BLOCK); ww_service(&E); }
    struct { float s; int n[4]; int nn; float d; } ev[2]; int ne = 1;
    const char *p = argv[2];
    if (!strcmp(p, "chord")) { ev[0].s = 0; ev[0].n[0] = 45; ev[0].n[1] = 57; ev[0].n[2] = 64; ev[0].n[3] = 69; ev[0].nn = 4; ev[0].d = 2; }
    else if (!strcmp(p, "lead")) { ev[0].s = 0; ev[0].n[0] = 69; ev[0].nn = 1; ev[0].d = 2; }
    else if (!strcmp(p, "bass")) { ev[0].s = 0; ev[0].n[0] = 36; ev[0].nn = 1; ev[0].d = 1.5f; ev[1].s = 1.5f; ev[1].n[0] = 43; ev[1].nn = 1; ev[1].d = .5f; ne = 2; }
    else if (!strcmp(p, "arp")) { ev[0].s = 0; ev[0].n[0] = 57; ev[0].n[1] = 60; ev[0].n[2] = 64; ev[0].nn = 3; ev[0].d = 3; }
    else { ev[0].s = 0; ev[0].n[0] = 60; ev[0].nn = 1; ev[0].d = 3; }
    float total = 0; for (int k = 0; k < ne; k++) if (ev[k].s + ev[k].d > total) total = ev[k].s + ev[k].d;
    total += 1.5f;
    const int N = (int)(total * SR / WW_BLOCK);
    FILE *f = fopen(argv[3], "wb");
    for (int b = 0; b < N; b++) {
        const float t0 = (float)b * WW_BLOCK / SR, t1 = (float)(b + 1) * WW_BLOCK / SR;
        for (int k = 0; k < ne; k++) {
            if (ev[k].s >= t0 && ev[k].s < t1) for (int j = 0; j < ev[k].nn; j++) ww_note_on(&E, ev[k].n[j], .85f);
            if (ev[k].s + ev[k].d >= t0 && ev[k].s + ev[k].d < t1) for (int j = 0; j < ev[k].nn; j++) ww_note_off(&E, ev[k].n[j]);
        }
        ww_render_f(&E, l, r, WW_BLOCK); ww_service(&E);
        float o[2 * WW_BLOCK]; for (int i = 0; i < WW_BLOCK; i++) { o[2 * i] = l[i]; o[2 * i + 1] = r[i]; }
        fwrite(o, sizeof o, 1, f);
    }
    fclose(f);
    return 0;
}
