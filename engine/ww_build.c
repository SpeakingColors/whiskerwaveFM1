/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Builds the chosen wavetable into RAM: every one of the 32 frames at every band-limited level, from the
 * harmonics stored in flash. The plugin's buildTable does the same per table (src/Tables.h): keep the
 * harmonics a level allows, with the cosine taper for FM and Bell tables, then an inverse FFT. */
#include "ww_tables.h"
#include "ww_math.h"

const uint16_t ww_lev_size[WW_NLEV] = {1024, 1024, 512, 512, 256, 128, 64, 32, 16};   /* samples per cycle of the top harmonic: 4, 8, 8, 16, 16, 16, 16, 16, 16 */
const uint16_t ww_lev_off[WW_NLEV] = {1, 1028, 2055, 2570, 3085, 3344, 3475, 3542, 3577};   /* each level: size + 3 guards */
int16_t ww_ram[WW_RAM_SAMPLES];

static float re_[WW_LEV_CAP], im_[WW_LEV_CAP], cs[WW_LEV_CAP / 4 + 1], tw_r[WW_LEV_CAP / 2], tw_i[WW_LEV_CAP / 2];
static int cs_ready;

/* cos(2 pi i / CAP) for i in 0..CAP/4; the other quarters by symmetry */
static float cos_cap(int i)
{
    i &= WW_LEV_CAP - 1;
    const int q = WW_LEV_CAP / 4;
    if (i <= q) return cs[i];
    if (i <= 2 * q) return -cs[2 * q - i];
    if (i <= 3 * q) return -cs[i - 2 * q];
    return cs[4 * q - i];
}
static float sin_cap(int i) { return cos_cap(i - WW_LEV_CAP / 4); }

/* in-place radix-2 inverse FFT of size n (a power of 2, at most WW_LEV_CAP): x[t] = sum X[k] e^{+j 2 pi k t / n} */
static void ifft(int n)
{
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re_[i]; re_[i] = re_[j]; re_[j] = t; t = im_[i]; im_[i] = im_[j]; im_[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const int step = WW_LEV_CAP / len, half = len >> 1;
        for (int k = 0; k < half; k++) { tw_r[k] = cos_cap(k * step); tw_i[k] = sin_cap(k * step); }   /* once a stage */
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < half; k++) {
                const float wr = tw_r[k], wi = tw_i[k];
                const int a = i + k, b = a + half;
                const float xr = re_[b] * wr - im_[b] * wi, xi = re_[b] * wi + im_[b] * wr;
                re_[b] = re_[a] - xr; im_[b] = im_[a] - xi;
                re_[a] += xr; im_[a] += xi;
            }
    }
}

static void cs_init(void)
{
    if (!cs_ready) {
        for (int i = 0; i <= WW_LEV_CAP / 4; i++) cs[i] = ww_cos_q(1.5707963268f * (float)i / (WW_LEV_CAP / 4));
        cs_ready = 1;
    }
}

/* one frame of table t at frame position fp (0..31, fractional: the spectra of the frames around it crossfaded),
 * every level, into dst (WW_FRAME_STRIDE samples) */
static void frame_build(const ww_table_t *t, float fp, int16_t *dst)
{
    const float to_q = 32767.f / ww_wt_peak;
    /* the stored frames around fp and the crossfade between them */
    int j = 0;
    while (j + 1 < t->nkeys && (float)t->key[j + 1] <= fp) j++;
    const int k0 = t->key[j], k1 = t->key[j + 1 < t->nkeys ? j + 1 : j];
    float w = k1 > k0 ? (fp - (float)k0) / (float)(k1 - k0) : 0.f;
    if (w < 0) w = 0;
    if (w > 1) w = 1;
    const int16_t *A = ww_spec + t->off + (uint32_t)j * WW_NH * 2;
    const int16_t *B = ww_spec + t->off + (uint32_t)(j + 1 < t->nkeys ? j + 1 : j) * WW_NH * 2;
    for (int l = 0; l < WW_NLEV; l++) {
        const int n = ww_lev_size[l], h = WW_NH >> l, t0 = (int)((float)h * 0.7f);
        for (int i = 0; i < n; i++) re_[i] = im_[i] = 0;
        for (int k = 1; k <= h && k < n / 2; k++) {
            float g = 1.f;
            if (t->taper && k > t0) g = 0.5f + 0.5f * cos_cap((int)((float)WW_LEV_CAP * 0.5f * (float)(k - t0) / (float)(h + 1 - t0)));
            const float ar = ((float)A[2 * (k - 1)] + (float)(B[2 * (k - 1)] - A[2 * (k - 1)]) * w) * ww_spec_scale * g;
            const float ai = ((float)A[2 * (k - 1) + 1] + (float)(B[2 * (k - 1) + 1] - A[2 * (k - 1) + 1]) * w) * ww_spec_scale * g;
            /* a real wave from its harmonics: half the amplitude on bin k, its mirror on n - k */
            re_[k] = 0.5f * ar; im_[k] = 0.5f * ai;
            re_[n - k] = 0.5f * ar; im_[n - k] = -0.5f * ai;
        }
        ifft(n);
        int16_t *o = dst + ww_lev_off[l];
        for (int i = 0; i < n; i++) {
            float v = re_[i] * to_q;
            v = v > 32767.f ? 32767.f : v < -32767.f ? -32767.f : v;
            o[i] = (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
        }
        o[-1] = o[n - 1]; o[n] = o[0]; o[n + 1] = o[1];
    }
}

static int clamp_table(int ti) { return ti < 0 ? 0 : ti >= ww_num_tables ? ww_num_tables - 1 : ti; }

void ww_table_build(int ti)
{
    cs_init();
    const ww_table_t *t = &ww_tables[clamp_table(ti)];
    for (int f = 0; f < WW_FRAMES; f++) frame_build(t, (float)f, ww_ram + (uint32_t)f * WW_FRAME_STRIDE);
}

int16_t ww_bram[2][WW_FRAME_STRIDE];

void ww_frame_build(int ti, float pos, int side)
{
    cs_init();
    if (pos < 0) pos = 0;
    if (pos > 1) pos = 1;
    frame_build(&ww_tables[clamp_table(ti)], pos * (WW_FRAMES - 1), ww_bram[side & 1]);
}
