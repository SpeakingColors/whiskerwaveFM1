/* Sets every factory preset's MASTER so a typical phrase peaks at -2 dBFS (basses -5.5 dBFS), and checks for bad samples.
 * Prints "name<TAB>master<TAB>peak<TAB>rms" lines; tools/apply_levels.py writes the masters back to presets/presets.json. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ww_engine.h"
#include "ww_presets.h"
#define SR 44117.647f
static ww_engine_t E;

static void block(float *pk, double *ss, long *n, int *bad)
{
    float l[WW_BLOCK], r[WW_BLOCK];
    ww_render_f(&E, l, r, WW_BLOCK);
    ww_service(&E);
    for (int i = 0; i < WW_BLOCK; i++) {
        if (!isfinite(l[i]) || !isfinite(r[i])) { (*bad)++; continue; }
        const float a = fabsf(l[i]) > fabsf(r[i]) ? fabsf(l[i]) : fabsf(r[i]);
        if (a > *pk) *pk = a;
        *ss += (double)l[i] * l[i] + (double)r[i] * r[i]; (*n) += 2;
    }
}
static void play(int i, float master, int keep, float *pk, float *rms, int *bad)
{
    ww_init(&E, SR);
    ww_load_preset(&E, i);
    if (!keep) ww_set_param(&E, WW_P_MASTER, master);
    float dummy = 0; double d2 = 0; long dn = 0; int db = 0;
    for (int k = 0; k < 200; k++) block(&dummy, &d2, &dn, &db);          /* table built, glides settled */
    const char *c = ww_presets[i].cat;
    int notes[4] = {60, 64, 67, 71}, nn = 4; float hold = 1.5f;
    if (!strcmp(c, "Bass")) { notes[0] = 36; nn = 1; }
    else if (!strcmp(c, "Lead")) { if (E.p[WW_P_POLY] < 1.5f) { notes[0] = 72; nn = 1; } else { notes[0] = 69; notes[1] = 72; notes[2] = 76; nn = 3; } }
    else if (!strcmp(c, "Arp")) { nn = 3; hold = 3.f; }
    else if (!strcmp(c, "FX")) { nn = 1; hold = 3.f; }
    *pk = 0; double ss = 0; long n = 0; *bad = 0;
    for (int k = 0; k < nn; k++) ww_note_on(&E, notes[k], .85f);
    for (int k = 0; k < (int)(hold * SR / WW_BLOCK); k++) block(pk, &ss, &n, bad);
    for (int k = 0; k < nn; k++) ww_note_off(&E, notes[k]);
    if (!strcmp(c, "Bass")) {                                           /* a second note: basses get played as lines */
        ww_note_on(&E, 43, .85f);
        for (int k = 0; k < (int)(.5f * SR / WW_BLOCK); k++) block(pk, &ss, &n, bad);
        ww_note_off(&E, 43);
    }
    for (int k = 0; k < (int)(1.f * SR / WW_BLOCK); k++) block(pk, &ss, &n, bad);
    *rms = (float)sqrt(ss / (n ? n : 1));
}
int main(void)
{
    int fails = 0;
    for (int i = 0; i < ww_num_presets; i++) {
        const float target = strcmp(ww_presets[i].cat, "Bass") ? -2.f : -5.5f;
        float m = -6.f, pk = 0, rms = 0; int bad = 0;
        play(i, 0, 1, &pk, &rms, &bad);                                  /* the stored MASTER first: this is the check */
        const float stored = E.p[WW_P_MASTER], sdb = 20.f * log10f(pk + 1e-9f);
        if (bad || fabsf(sdb - target) > .5f) { fprintf(stderr, "FAIL %s: peak %.2f dB with its stored master (target %.1f), %d bad samples: run make levels\n", ww_presets[i].name, sdb, target, bad); fails++; }
        /* the master that puts the peak on the target: bisection (the peak only grows with the master) */
        float lo = -60.f, hi = 24.f, best = stored, berr = 1e9f; m = stored;
        for (int it = 0; it < 16; it++) {
            play(i, m, 0, &pk, &rms, &bad);
            const float pdb = 20.f * log10f(pk + 1e-9f);
            if (fabsf(pdb - target) < berr) { berr = fabsf(pdb - target); best = m; }
            if (berr < .1f) break;
            if (pdb > target) hi = m; else lo = m;
            m = (lo + hi) * .5f;
        }
        m = best;
        printf("%s\t%.1f\t%.2f\t%.1f\t%d\n", ww_presets[i].name, m, sdb, 20.f * log10f(rms + 1e-9f), bad);
    }
    return fails != 0;
}
