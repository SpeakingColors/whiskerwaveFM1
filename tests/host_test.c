/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Host tests for the WhiskerWave FM1 engine.
 *   host_test                 run every check, print the numbers, exit 1 on a failure
 *   host_test render OUT.f32 TABLE POS NOTE UNI UDET UMODE SECONDS
 *                             one held note as raw float32 stereo (for tools/compare_plugin.py) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../engine/ww_engine.h"
#include "../engine/ww_math.h"
#include "../engine/ww_tables.h"
#include "../engine/ww_fx.h"

#define SR 44117.647f                 /* the FM-1's rate: 24 MHz / 544 */
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static ww_engine_t E;
static int find_table(const char *name)
{
    for (int i = 0; i < ww_num_tables; i++) if (!strcmp(ww_tables[i].name, name)) return i;
    return -1;
}

static void blk(int32_t *a, int32_t *b) { ww_render(&E, a, b, WW_BLOCK); ww_service(&E); }
static void settle(void) { int32_t a[WW_BLOCK], b[WW_BLOCK]; for (int k = 0; k < 80; k++) blk(a, b); }   /* table built, glides done */

static float *render(int n, float *right)        /* n samples, left returned (malloc), right optional */
{
    float *l = malloc(sizeof(float) * n);
    int32_t L[WW_BLOCK], R[WW_BLOCK];
    for (int i = 0; i < n; i += WW_BLOCK) {
        blk(L, R);
        for (int k = 0; k < WW_BLOCK && i + k < n; k++) { l[i + k] = L[k] / 32768.f; if (right) right[i + k] = R[k] / 32768.f; }
    }
    return l;
}

/* ---- maths */
static void test_math(void)
{
    double e1 = 0, e2 = 0;
    for (float x = -30; x <= 30; x += 0.0137f) { double r = fabs(ww_exp2(x) / exp2(x) - 1); if (r > e1) e1 = r; }
    for (float x = 1e-4f; x < 1e4f; x *= 1.013f) { double r = fabs(ww_log2(x) - log2(x)); if (r > e2) e2 = r; }
    printf("math: exp2 rel err %.2e, log2 abs err %.2e\n", e1, e2);
    CHECK(e1 < 1e-6, "exp2 error %.2e", e1);
    CHECK(e2 < 2e-6, "log2 error %.2e", e2);
}

/* ---- aliasing: a saw at several notes; energy away from the harmonics, against the harmonics.
 * 4-term Blackman-Harris window (side lobes under -92 dB) on 16384 samples, so leakage stays below what is measured. */
#define AN 16384
static double fre[AN], fim[AN];
static void fft(int n)
{
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit;
        if (i < j) { double t = fre[i]; fre[i] = fre[j]; fre[j] = t; t = fim[i]; fim[i] = fim[j]; fim[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) { const double a = -2 * M_PI / len;
        for (int i = 0; i < n; i += len) for (int k = 0; k < len / 2; k++) {
            const double wr = cos(a * k), wi = sin(a * k); const int p = i + k, q = p + len / 2;
            const double xr = fre[q] * wr - fim[q] * wi, xi = fre[q] * wi + fim[q] * wr;
            fre[q] = fre[p] - xr; fim[q] = fim[p] - xi; fre[p] += xr; fim[p] += xi; } }
}
static double alias_db(const float *x, int n, double f0)
{
    for (int i = 0; i < AN; i++) {
        const double t = 2 * M_PI * i / (AN - 1);
        const double w = 0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2 * t) - 0.01168 * cos(3 * t);
        fre[i] = x[n - AN + i] * w; fim[i] = 0;
    }
    fft(AN);
    double num = 0, den = 0;
    for (int k = 1; k < AN / 2; k++) {
        const double f = k * (double)SR / AN, p = fre[k] * fre[k] + fim[k] * fim[k];
        const double h = f / f0, d = fabs(h - floor(h + 0.5)) * f0;       /* Hz from the nearest harmonic */
        if (d < 5.0 * SR / AN) den += p; else num += p;
    }
    return 10 * log10(num / den + 1e-30);
}

static void test_alias(void)
{
    const int saw = find_table("Sine to Saw");
    CHECK(saw >= 0, "table Sine to Saw missing");
    if (saw < 0) return;
    printf("aliasing (Sine to Saw at the saw end, one voice):\n");
    const int notes[] = {36, 48, 60, 72, 84, 96, 108};
    for (int i = 0; i < 7; i++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, saw); ww_set_param(&E, WW_P_POS, 1); ww_set_param(&E, WW_P_RND, 0);
        ww_set_param(&E, WW_P_ATK, 1); ww_set_param(&E, WW_P_SUS, 1);
        settle();
        ww_note_on(&E, notes[i], 1);
        const int n = AN + 4096; float *x = render(n, 0);
        const double db = alias_db(x, n, 440.0 * pow(2, (notes[i] - 69) / 12.0));
        /* the plugin's own (2048-sample frames, linear reads): about -54 dB at note 36, -66 at 48, lower above */
        const double limit = notes[i] <= 36 ? -55 : -60;
        printf("  note %3d: %6.1f dB (limit %.0f)\n", notes[i], db, limit);
        CHECK(db < limit, "note %d aliasing %.1f dB", notes[i], db);
        free(x);
    }
}

/* ---- clicks: a click is a sudden bend in the wave. The largest second difference (x[i] - 2 x[i-1] + x[i-2]) during a change,
 * against the note's peak, in dB. A held sine at 131 Hz gives about -69 dB; a voice cut dead in mid-wave gives about 0 dB. */
static double bend_db(const float *x, int a, int b, double peak)
{
    double m = 0; for (int i = a + 2; i < b; i++) { double d = fabs(x[i] - 2 * x[i - 1] + x[i - 2]); if (d > m) m = d; }
    return 20 * log10(m / peak + 1e-12);
}
static double peak_of(const float *x, int a, int b) { double m = 0; for (int i = a; i < b; i++) if (fabs(x[i]) > m) m = fabs(x[i]); return m; }

static void test_clicks(void)
{
    printf("clicks (sharpest bend during the change, dB against the note; a hard cut is about 0 dB):\n");
    /* the attack's own corner: the same notes starting from silence. A change may bend no more than that. */
    double fresh = -200;
    for (int k = 0; k < 2; k++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw")); ww_set_param(&E, WW_P_RND, 0); ww_set_param(&E, WW_P_ATK, 0.5f);
        settle(); ww_note_on(&E, k ? 55 : 48, 1);
        float *x = render(22050, 0); const double pk = peak_of(x, 11025, 22050), b = bend_db(x, 0, 4096, pk); free(x);
        if (b > fresh) fresh = b;
    }
    printf("  %-18s %6.1f dB (a note from silence, 0.5 ms attack)\n", "reference", fresh);
    struct { const char *what; int poly, second; float atk; } cases[] = {
        {"repeat same note", 8, 48, 0.5f}, {"steal (poly 1)", 1, 55, 0.5f}, {"new note (poly 8)", 8, 55, 0.5f}, {"release, 1 ms", 8, -1, 0.5f}};
    for (int c = 0; c < 4; c++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw")); ww_set_param(&E, WW_P_RND, 0);
        ww_set_param(&E, WW_P_POLY, cases[c].poly); ww_set_param(&E, WW_P_ATK, cases[c].atk);
        if (cases[c].second < 0) ww_set_param(&E, WW_P_REL, 1);
        settle();
        ww_note_on(&E, 48, 1);
        float *x = render(22050, 0); const double pk = peak_of(x, 11025, 22050), held = bend_db(x, 11025, 22050, pk); free(x);
        if (cases[c].second < 0) ww_note_off(&E, 48); else ww_note_on(&E, cases[c].second, 1);
        x = render(4096, 0);
        const double db = bend_db(x, 0, 4096, pk);
        printf("  %-18s %6.1f dB (held note %.1f dB)\n", cases[c].what, db, held);
        CHECK(db < -40 || db <= fresh + 1.0, "%s: %.1f dB, from silence %.1f dB", cases[c].what, db, fresh);
        free(x);
    }
    /* a knob jump: POS 0 to 1 at once glides over 15 ms */
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_POS, 1);
    int32_t a[WW_BLOCK], b[WW_BLOCK]; int blocks = 0;
    blk(a, b); const float first = E.gl[WW_P_POS].cur;
    while (E.gl[WW_P_POS].cur < 1 && blocks < 1000) { blk(a, b); blocks++; }
    const float ms = (blocks + 1) * WW_BLOCK * 1000.f / SR;
    printf("  position jump: %.3f after one block, there after %.1f ms\n", first, ms);
    CHECK(first < 0.1f && ms > 13 && ms < 17, "position glide %.3f, %.1f ms", first, ms);
}

/* ---- table change: the old sound fades out without a click, the new one comes back */
static void test_table_change(void)
{
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_RND, 0); ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw")); settle();
    ww_note_on(&E, 48, 1);
    float *x = render(22050, 0); const double pk = peak_of(x, 11025, 22050); free(x);
    ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw") + 1);
    x = render(8192, 0);
    int quiet = 0; while (quiet < 8192 && fabs(x[quiet]) > 1e-5) quiet++;    /* where the fade-out ends */
    const double db = bend_db(x, 0, quiet, pk), back = peak_of(x, 6000, 8192);
    printf("table change: fade-out bend %.1f dB, silent after %.1f ms, level after %.3f\n", db, quiet * 1000.0 / SR, back);
    CHECK(db < -40 && back > 0.01 && quiet < 600, "table change: bend %.1f dB, quiet at %d, level after %.3f", db, quiet, back);
    free(x);
}



/* ---- unison aliasing: 8 voices, no detune (all on the harmonics, so aliasing is measurable); the side voices read
 * linearly on the oversampled levels (WW_HQ_VOICES): limit 6 dB above the one-voice limits */
static void test_alias_unison(void)
{
    printf("aliasing, 8 unison voices at one pitch (Sine to Saw at the saw end):\n");
    static const int notes[4] = {48, 60, 84, 108};
    for (int k = 0; k < 4; k++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw")); ww_set_param(&E, WW_P_POS, 1); ww_set_param(&E, WW_P_RND, 1);
        ww_set_param(&E, WW_P_SUS, 1); ww_set_param(&E, WW_P_UNI, 8); ww_set_param(&E, WW_P_UDET, 0);
        settle(); ww_note_on(&E, notes[k], 1);
        const int n = AN + 4096; float *x = render(n, 0);
        const double db = alias_db(x, n, 440.0 * pow(2, (notes[k] - 69) / 12.0));
        printf("  note %3d: %6.1f dB\n", notes[k], db);
        CHECK(db < -54, "unison note %d aliasing %.1f dB", notes[k], db);
        free(x);
    }
}

/* ---- filter: LP 24 at 1 kHz takes the saw's 8th harmonic (4.2 kHz, note 60) down by 30 dB or more; high resonance stays finite */
static double band_db(const float *x, int n, double f)
{
    double re = 0, im = 0, en = 0;
    for (int i = n - 8192; i < n; i++) { const double w = 0.5 - 0.5 * cos(2 * M_PI * (i - (n - 8192)) / 8192.0); re += x[i] * w * cos(2 * M_PI * f * i / SR); im += x[i] * w * sin(2 * M_PI * f * i / SR); en += 1; }
    return 10 * log10((re * re + im * im) / (en * en) + 1e-30);
}
static void test_filter(void)
{
    double h[2];
    for (int k = 0; k < 2; k++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw")); ww_set_param(&E, WW_P_POS, 1); ww_set_param(&E, WW_P_SUS, 1);
        if (k) { ww_set_param(&E, WW_P_FTYPE, 2); ww_set_param(&E, WW_P_CUT, 1000); }
        settle(); ww_note_on(&E, 60, 1);
        float *x = render(16384, 0);
        h[k] = band_db(x, 16384, 16 * 261.63) - band_db(x, 16384, 261.63);
        free(x);
    }
    printf("filter LP 24 at 1 kHz: 16th harmonic (2 octaves up) %.1f dB against the fundamental (unfiltered %.1f dB)\n", h[1], h[0]);
    CHECK(h[1] < h[0] - 40, "LP 24 cut only %.1f dB", h[0] - h[1]);
    int bad = 0; double pk = 0;
    for (int t = 1; t < WW_NFILT; t++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_FTYPE, t); ww_set_param(&E, WW_P_RES, 1); ww_set_param(&E, WW_P_FDRIVE, 1);
        ww_set_param(&E, WW_P_M1S, 1); ww_set_param(&E, WW_P_M1D, 3); ww_set_param(&E, WW_P_M1A, 1); ww_set_param(&E, WW_P_L1RATE, 7);
        ww_set_param(&E, WW_P_CUT, 800); settle();
        ww_note_on(&E, 48, 1); ww_note_on(&E, 55, 1);
        float *x = render(22050, 0);
        for (int i = 0; i < 22050; i++) { if (!isfinite(x[i])) bad++; if (fabs(x[i]) > pk) pk = fabs(x[i]); }
        free(x);
    }
    printf("filter: all %d models at full resonance and drive with a fast LFO on cutoff: peak %.2f, bad samples %d\n", WW_NFILT - 1, pk, bad);
    CHECK(bad == 0 && pk < 1.0, "filters: %d bad samples, peak %.2f", bad, pk);
}

/* ---- warps: aliasing on a saw at note 72, and nothing breaks */
static void test_warps(void)
{
    static const char *names[6] = {"none", "bend", "PWM", "sync", "fold", "clip"};
    /* limits: the plugin's Normal quality with the same table, note and amount, measured by tools/plugin_warp_alias.py
     * (bend -25.7, sync -12.6, fold -27.2, clip -34.4 dB; the plugin has no PWM warp); ours must be at least 3 dB cleaner */
    static const float lim[6] = {0, -28.7f, -60.f, -15.6f, -30.2f, -37.4f};
    printf("warps at amount 0.6 (aliasing, Sine to Saw at the saw end, note 72; limit = the plugin's Normal quality minus 3 dB):\n");
    for (int wv = 1; wv < 6; wv++) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw")); ww_set_param(&E, WW_P_POS, 1); ww_set_param(&E, WW_P_RND, 0);
        ww_set_param(&E, WW_P_SUS, 1); ww_set_param(&E, WW_P_WARP, wv); ww_set_param(&E, WW_P_WAMT, 0.6f);
        settle(); ww_note_on(&E, 72, 1);
        const int n = AN + 4096; float *x = render(n, 0);
        int bad = 0; for (int i = 0; i < n; i++) if (!isfinite(x[i])) bad++;
        const double db = alias_db(x, n, 440.0 * pow(2, 3 / 12.0));
        printf("  %-5s %6.1f dB (limit %.1f)\n", names[wv], db, lim[wv]);
        CHECK(bad == 0 && db < lim[wv], "warp %s: aliasing %.1f dB, %d bad", names[wv], db, bad);
        free(x);
    }
}

/* ---- arp: 1/16 at 120 BPM is a note every 125 ms */
static void test_arp(void)
{
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_ARP, 1); ww_set_param(&E, WW_P_TEMPO, 120); ww_set_param(&E, WW_P_ARPDIV, 2);
    ww_set_param(&E, WW_P_ATK, 0.5f); ww_set_param(&E, WW_P_DEC, 30); ww_set_param(&E, WW_P_SUS, 0); ww_set_param(&E, WW_P_REL, 5);
    ww_set_param(&E, WW_P_RND, 0); settle();
    ww_note_on(&E, 60, 1); ww_note_on(&E, 64, 1); ww_note_on(&E, 67, 1);
    const int n = (int)(SR * 2); float *x = render(n, 0);
    int onsets = 0, last = -100000; double first = -1, gaps = 0;
    for (int i = 64; i < n; i++) {
        double e0 = 0, e1 = 0; for (int k = 0; k < 32; k++) { e0 += fabs(x[i - 64 + k]); e1 += fabs(x[i - 32 + k]); }
        if (e1 > 0.2 && e1 > 4 * e0 && i - last > 2000) { if (first < 0) first = i; else gaps += i - last; if (onsets) {} onsets++; last = i; }
    }
    const double step_ms = onsets > 1 ? gaps / (onsets - 1) * 1000 / SR : 0;
    printf("arp: %d notes in 2 s at 1/16 and 120 BPM, %.1f ms apart (125 expected)\n", onsets, step_ms);
    CHECK(onsets >= 15 && onsets <= 17 && fabs(step_ms - 125) < 3, "arp: %d notes, %.1f ms", onsets, step_ms);
    free(x);
}

/* ---- delay: 1/4 at 120 BPM echoes 500 ms after the note */
static void test_delay(void)
{
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_DLMIX, 1); ww_set_param(&E, WW_P_DLFB, 0); ww_set_param(&E, WW_P_DLDIV, 8); ww_set_param(&E, WW_P_TEMPO, 120);
    ww_set_param(&E, WW_P_DLPING, 0);
    ww_set_param(&E, WW_P_ATK, 0.5f); ww_set_param(&E, WW_P_DEC, 10); ww_set_param(&E, WW_P_SUS, 0); ww_set_param(&E, WW_P_REL, 2);
    settle(); ww_note_on(&E, 60, 1);
    const int n = (int)(SR * 0.8); float *x = render(n, 0);
    int echo = -1; for (int i = (int)(SR * 0.2); i < n; i++) if (fabs(x[i]) > 0.01) { echo = i; break; }
    const double ms = echo * 1000.0 / SR;
    printf("delay: echo at %.1f ms (500 expected; the limiter adds %.1f ms to both)\n", ms, WW_LIM_LA * 1000.0 / SR);
    CHECK(echo > 0 && fabs(ms - 500 - WW_LIM_LA * 1000.0 / SR) < 3, "delay echo at %.1f ms", ms);
    free(x);
}

/* ---- every FX on, loud chord, master +12 dB: never over the ceiling, never NaN */
static void test_fx_safe(void)
{
    ww_init(&E, SR);
    const struct { int id; float v; } set[] = {
        {WW_P_UNI, 8}, {WW_P_UMODE, 1}, {WW_P_LOWCUT, 40}, {WW_P_EQLO, 6}, {WW_P_EQMID, 6}, {WW_P_EQHI, 6}, {WW_P_DRV, 1}, {WW_P_CHMIX, 1},
        {WW_P_DLMIX, 1}, {WW_P_DLFB, 0.95f}, {WW_P_RVMIX, 1}, {WW_P_RVSIZE, 1}, {WW_P_DSAMT, 1}, {WW_P_OPTO, 1}, {WW_P_OTT, 1},
        {WW_P_MB, 1}, {WW_P_MBIN, 12}, {WW_P_MONOB, 150}, {WW_P_WIDTH, 2}, {WW_P_CLIP, 1}, {WW_P_MASTER, 12}, {WW_P_CEIL, -1}};
    for (unsigned k = 0; k < sizeof set / sizeof set[0]; k++) ww_set_param(&E, set[k].id, set[k].v);
    settle();
    for (int k = 0; k < 6; k++) ww_note_on(&E, 36 + k * 5, 1);
    const int n = (int)(SR * 4); float *r = malloc(sizeof(float) * n), *l = render(n, r);
    double pk = 0; int bad = 0;
    for (int i = 0; i < n; i++) { if (!isfinite(l[i]) || !isfinite(r[i])) bad++; if (fabs(l[i]) > pk) pk = fabs(l[i]); if (fabs(r[i]) > pk) pk = fabs(r[i]); }
    printf("all FX, 6 notes x 8 unison, master +12 dB: peak %.4f (ceiling %.4f), bad samples %d\n", pk, pow(10, -1 / 20.0), bad);
    CHECK(bad == 0 && pk <= pow(10, -1 / 20.0) + 1e-4, "FX safety: peak %.4f, %d bad", pk, bad);
    free(l); free(r);
    /* the same with the tail: everything dies away */
    for (int k = 0; k < 6; k++) ww_note_off(&E, 36 + k * 5);
    ww_set_param(&E, WW_P_DLFB, 0.3f);
    l = render((int)(SR * 12), 0); double tail = 0;
    for (int i = (int)(SR * 11); i < (int)(SR * 12); i++) if (fabs(l[i]) > tail) tail = fabs(l[i]);
    printf("  12 s after the notes end: peak %.1e\n", tail);
    CHECK(tail < 2e-3, "FX tail still %.1e after 12 s", tail);
    free(l);
}


/* ---- every parameter at random, many times: never a bad sample, never over the ceiling */
static void test_fuzz(void)
{
    uint32_t seed = 12345; int bad = 0, over = 0, runs = 0, cpu_max = 0, cpu_over = 0; double worst = 0;
    for (int run = 0; run < 400; run++) {
        ww_init(&E, SR);
        for (int i = 0; i < WW_NPARAMS; i++) {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            const ww_param_info_t *pi = &ww_param_info[i];
            float u = (float)(seed >> 8) / 16777216.f;
            if (run % 4 == 0) u = u < .5f ? 0.f : 1.f;          /* every fourth run: the extremes */
            ww_set_param(&E, i, pi->lo + u * (pi->hi - pi->lo));
        }
        ww_set_param(&E, WW_P_MASTER, 0); ww_set_param(&E, WW_P_ARP, (run & 1) ? 1.f : 0.f);
        const float ceil_g = powf(10.f, E.p[WW_P_CEIL] / 20.f);
        settle();
        for (int k = 0; k < 4; k++) ww_note_on(&E, 30 + (int)(seed % 60u) + k * 7, 1);
        float *r = malloc(sizeof(float) * 22080), *l = malloc(sizeof(float) * 22080);
        for (int i = 0; i < 22050; i += WW_BLOCK) {
            ww_render_f(&E, l + i, r + i, WW_BLOCK); ww_service(&E);
            const int fxc = ww_cpu_estimate(&E); if (fxc > cpu_max) cpu_max = fxc;
            /* notes started with the FX already on must fit: the budget is checked at note on */
            if (fxc > WW_CPU_BUDGET && i < WW_BLOCK * 4) cpu_over++;
        }
        for (int i = 0; i < 22050; i++) {
            if (!isfinite(l[i]) || !isfinite(r[i])) bad++;
            else { const double a = fabs(l[i]) > fabs(r[i]) ? fabs(l[i]) : fabs(r[i]); if (a > ceil_g * 1.0001) over++; if (a > worst) worst = a; }
        }
        for (int k = 0; k < 4; k++) ww_note_off(&E, 30 + (int)(seed % 60u) + k * 7);
        free(l); free(r); runs++;
    }
    printf("fuzz: %d runs with every parameter at random (a quarter at the extremes): %d bad samples, %d over the ceiling, peak %.3f;\n"
           "      CPU estimate at most %d of %d device instructions a sample\n", runs, bad, over, worst, cpu_max, WW_CPU_BUDGET);
    CHECK(bad == 0 && over == 0, "fuzz: %d bad, %d over the ceiling", bad, over);
    CHECK(cpu_over == 0, "fuzz: the CPU estimate went over the budget %d times", cpu_over);
}

static void test_ram(void)
{
    const unsigned eng = (unsigned)sizeof(ww_engine_t), fx = ww_fx_ram_bytes(), tab = (unsigned)sizeof ww_ram + (unsigned)sizeof ww_bram;
    printf("RAM: built tables (A, and B's two frames) %u, FX %u, engine %u: %u bytes (%.0f KiB); the FM-1 app has about 432 KiB\n", tab, fx, eng, tab + fx + eng, (tab + fx + eng) / 1024.0);
    CHECK(tab + fx + eng < 420u * 1024u, "RAM %u bytes", tab + fx + eng);
}

static void test_speed_all(void)
{
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_UNI, 8); ww_set_param(&E, WW_P_UMODE, 1); ww_set_param(&E, WW_P_FTYPE, 2); ww_set_param(&E, WW_P_FDRIVE, .5f);
    ww_set_param(&E, WW_P_CHMIX, .3f); ww_set_param(&E, WW_P_DLMIX, .2f); ww_set_param(&E, WW_P_RVMIX, .2f); ww_set_param(&E, WW_P_DSAMT, .5f);
    ww_set_param(&E, WW_P_OPTO, 1); ww_set_param(&E, WW_P_OTT, .3f); ww_set_param(&E, WW_P_MB, 1); ww_set_param(&E, WW_P_DRV, .3f); ww_set_param(&E, WW_P_CLIP, .5f);
    settle();
    for (int i = 0; i < 8; i++) ww_note_on(&E, 48 + i * 3, 1);
    float L[WW_BLOCK], R[WW_BLOCK];
    const int blocks = 44100 * 4 / WW_BLOCK;
    clock_t c0 = clock();
    for (int i = 0; i < blocks; i++) ww_render_f(&E, L, R, WW_BLOCK);
    const double s = (double)(clock() - c0) / CLOCKS_PER_SEC;
    printf("host speed, everything on (8 notes x 8 unison, filter, all FX): %.1f%% of real time\n", 100 * s / 4);
}
/* ---- level and release: a held note's peak, and silence after its release */
static void test_level(void)
{
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_TABLE, find_table("Sine to Saw") >= 0 ? find_table("Sine to Saw") : 0); ww_set_param(&E, WW_P_POS, 0);
    settle();
    ww_note_on(&E, 60, 1);
    float *x = render(44100, 0); double pk = 0; for (int i = 0; i < 44100; i++) if (fabs(x[i]) > pk) pk = fabs(x[i]); free(x);
    /* plugin: level 0.75 x 0.5 osc amp x the envelope's peak 1.0 x master -6 dB x the centre pan 0.707, on a full-scale sine */
    const double want = 0.75 * 0.5 * 1.0 * pow(10, -6 / 20.0) * sqrt(0.5);
    printf("level: sine peak %.4f (%.1f dBFS), the plugin's maths gives %.4f\n", pk, 20 * log10(pk), want);
    CHECK(fabs(20 * log10(pk / want)) < 0.5, "sine peak %.4f, expected %.4f", pk, want);
    ww_note_off(&E, 60);
    x = render(44100, 0); double tail = 0; for (int i = 22050; i < 44100; i++) if (fabs(x[i]) > tail) tail = fabs(x[i]); free(x);
    printf("release: peak %.1e after 0.5 s, voices left %d\n", tail, ww_active_voices(&E));
    CHECK(tail < 1e-4 && ww_active_voices(&E) == 0, "release left %.1e and %d voices", tail, ww_active_voices(&E));
}

/* ---- host CPU (only a hint: the FM-1 is measured on the unit) */
static void test_speed(void)
{
    ww_init(&E, SR);
    ww_set_param(&E, WW_P_UNI, 8); ww_set_param(&E, WW_P_UMODE, 1);
    for (int i = 0; i < 8; i++) ww_note_on(&E, 48 + i * 3, 1);
    int32_t L[WW_BLOCK], R[WW_BLOCK];
    const int blocks = 44100 * 4 / WW_BLOCK;
    clock_t c0 = clock();
    for (int i = 0; i < blocks; i++) ww_render(&E, L, R, WW_BLOCK);
    const double s = (double)(clock() - c0) / CLOCKS_PER_SEC;
    printf("host speed: 8 notes x 8 unison, 4 s of audio in %.3f s (%.1f%% of real time)\n", s, 100 * s / 4);
}

static void test_size(void)
{
    unsigned keys = 0;
    for (int i = 0; i < ww_num_tables; i++) keys += ww_tables[i].nkeys;
    printf("tables: %d, stored frames %u (%u bytes of flash), built table %u bytes of RAM\n",
           ww_num_tables, keys, keys * WW_NH * 4u, (unsigned)sizeof ww_ram);
    clock_t c0 = clock();
    for (int i = 0; i < ww_num_tables; i++) ww_table_build(i);
    printf("table build on the host: %.2f ms each\n", 1000.0 * (clock() - c0) / CLOCKS_PER_SEC / ww_num_tables);
}

int main(int argc, char **argv)
{
    if (argc == 10 && !strcmp(argv[1], "render")) {
        ww_init(&E, SR);
        ww_set_param(&E, WW_P_TABLE, atoi(argv[3])); ww_set_param(&E, WW_P_POS, atof(argv[4]));
        ww_set_param(&E, WW_P_UNI, atoi(argv[6])); ww_set_param(&E, WW_P_UDET, atof(argv[7])); ww_set_param(&E, WW_P_UMODE, atoi(argv[8]));
        ww_set_param(&E, WW_P_RND, 0); ww_set_param(&E, WW_P_ATK, 1); ww_set_param(&E, WW_P_SUS, 1);
        settle();
        ww_note_on(&E, atoi(argv[5]), 1);
        const int n = (int)(atof(argv[9]) * SR) / WW_BLOCK * WW_BLOCK;
        float *r = malloc(sizeof(float) * n), *l = render(n, r);
        FILE *f = fopen(argv[2], "wb");
        for (int i = 0; i < n; i++) { fwrite(&l[i], 4, 1, f); fwrite(&r[i], 4, 1, f); }
        fclose(f); free(l); free(r);
        return 0;
    }
    test_size();
    test_math();
    test_level();
    test_alias();
    test_clicks();
    test_table_change();
    test_alias_unison();
    test_filter();
    test_warps();
    test_arp();
    test_delay();
    test_fx_safe();
    test_fuzz();
    test_ram();
    test_speed();
    test_speed_all();
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
