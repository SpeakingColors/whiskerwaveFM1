/* Every factory preset played and checked: no bad samples, no DC, the low end mono, no clicks where notes start and stop,
 * no harsh top end, the level. Prints one line a preset; exits 1 if a preset fails a hard limit.
 *   clicks: the sharpest second difference of the output in the first 6 ms after note on and after note off, against
 *           the sharpest in the 6 to 60 ms after note on (before note off), while the sound is loud; a click is far
 *           sharper than the sound itself and big against the note
 *   mono:   side against mid under 120 Hz (dB); basses must be mono there
 *   top:    energy above 12 kHz against all (dB), for harshness
 *   DC:     the mean of the output over the held notes */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ww_engine.h"
#include "ww_presets.h"
#define SR 44117.647f
#define N 176470
static ww_engine_t E;
static float L[N + 64], R[N + 64];   /* N is a constant: 4 s */

static double band_ratio(const float *a, const float *b, int n, double f_lo, double f_hi, int side)
{   /* energy of (a - b) / 2 (side) or (a + b) / 2 (mid) between f_lo and f_hi, by a crude one-pole band */
    double lp[4] = {0}, hp[4] = {0}, e = 0;               /* four one-poles each way: 24 dB an octave */
    const double kl = 1 - exp(-6.2831853 * f_hi / SR), kh = 1 - exp(-6.2831853 * f_lo / SR);
    for (int i = 0; i < n; i++) {
        double x = side ? (a[i] - b[i]) * .5 : (a[i] + b[i]) * .5;
        if (f_hi < .45 * SR) for (int k = 0; k < 4; k++) { lp[k] += (x - lp[k]) * kl; x = lp[k]; }
        for (int k = 0; k < 4; k++) { hp[k] += (x - hp[k]) * kh; x = x - hp[k]; }
        e += x * x;
    }
    return e;
}
static double sharp(const float *x, int a, int b)
{
    double m = 0; if (a < 2) a = 2; if (b > N) b = N;
    for (int i = a; i < b; i++) { const double d = fabs(x[i] - 2 * x[i - 1] + x[i - 2]); if (d > m) m = d; }
    return m;
}
int main(void)
{
    int fails = 0;
    printf("%-24s %6s %7s %7s %7s %8s %7s\n", "preset", "peak", "click+", "click-", "mono<120", "top>12k", "DC");
    for (int i = 0; i < ww_num_presets; i++) {
        ww_init(&E, SR); ww_load_preset(&E, i);
        float l[WW_BLOCK], r[WW_BLOCK];
        for (int k = 0; k < 200; k++) { ww_render_f(&E, l, r, WW_BLOCK); ww_service(&E); }
        const char *c = ww_presets[i].cat; const int bass = !strcmp(c, "Bass");
        int notes[4] = {57, 60, 64, 67}, nn = 4;
        if (bass) { notes[0] = 36; nn = 1; } else if (!strcmp(c, "Lead") && E.p[WW_P_POLY] < 1.5f) { notes[0] = 69; nn = 1; }
        const int on = (int)(.25f * SR) / WW_BLOCK * WW_BLOCK, off = (int)(2.25f * SR) / WW_BLOCK * WW_BLOCK;
        for (int s = 0; s < N; s += WW_BLOCK) {
            if (s == on) for (int k = 0; k < nn; k++) ww_note_on(&E, notes[k], .9f);
            if (s == off) for (int k = 0; k < nn; k++) ww_note_off(&E, notes[k]);
            ww_render_f(&E, L + s, R + s, WW_BLOCK); ww_service(&E);
        }
        int bad = 0; double pk = 0, dc = 0;
        for (int s = 0; s < N; s++) { if (!isfinite(L[s]) || !isfinite(R[s])) bad++; else { if (fabs(L[s]) > pk) pk = fabs(L[s]); if (fabs(R[s]) > pk) pk = fabs(R[s]); } }
        for (int s = on + (int)(.5f * SR); s < off; s++) dc += (L[s] + R[s]) * .5;
        dc /= (off - on - (int)(.5f * SR));
        /* clicks: the jump at note on / off against the sound's own sharpness while held */
        const int ms6 = (int)(.006f * SR), ms60 = (int)(.06f * SR);
        const double held = fmax(sharp(L, on + ms6, on + ms60), sharp(R, on + ms6, on + ms60)) + 1e-9;
        const double held_off = fmax(sharp(L, off - ms60, off), sharp(R, off - ms60, off)) + 1e-9;
        const double con = fmax(sharp(L, on, on + ms6), sharp(R, on, on + ms6)), coff = fmax(sharp(L, off, off + ms6), sharp(R, off, off + ms6));
        const double clk_on = 20 * log10(con / held + 1e-9), clk_off = 20 * log10(coff / fmax(held_off, held * .05) + 1e-9);
        const double mono = 10 * log10((band_ratio(L + on, R + on, off - on, 25, 120, 1) + 1e-12) / (band_ratio(L + on, R + on, off - on, 25, 120, 0) + 1e-12));
        const double top = 10 * log10((band_ratio(L + on, R + on, off - on, 12000, 30000, 0) + 1e-12) / (band_ratio(L + on, R + on, off - on, 20, 30000, 0) + 1e-12));
        int f = 0; char why[96] = "";
        if (bad) { f = 1; strcat(why, " bad samples"); }
        if (fabs(dc) > 2e-3) { f = 1; strcat(why, " DC"); }
        /* a click: far sharper than the sound itself, and big against the note (a 1-sample step is 0 dB, a 2 ms ramp -39) */
        if ((clk_on > 12 && 20 * log10(con / (pk + 1e-9)) > -30) || (clk_off > 12 && 20 * log10(coff / (pk + 1e-9)) > -30)) { f = 1; strcat(why, " click"); }
        if (bass && mono > -20) { f = 1; strcat(why, " bass not mono"); }
        if (top > -12) { f = 1; strcat(why, " harsh top"); }
        printf("%-24s %6.1f %7.1f %7.1f %8.1f %8.1f %7.4f%s\n", ww_presets[i].name, 20 * log10(pk + 1e-9), clk_on, clk_off, mono, top, dc, f ? "  FAIL:" : "");
        if (f) { printf("    %s\n", why); fails++; }
    }
    printf("%d of %d presets fail\n", fails, ww_num_presets);
    return fails != 0;
}
