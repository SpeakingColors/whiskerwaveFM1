/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* WhiskerWave FM1 engine. See ww_engine.h. Ported from the WhiskerWave plugin (SpeakingColors/Whiskerwave-vst):
 * the unison laws and the envelope from src/Voice.h and src/Mod.h, the table read from src/Voice.h tableRead
 * (frame crossfade, the level picked from the top frequency); 4-point Hermite where the plugin reads linearly
 * from 2048-sample frames (ours are shorter). Warps, LFOs, matrix and arp are our own, sized for the FM-1. */
#include "ww_engine.h"
#include "ww_math.h"
#include "ww_tables.h"
#include "ww_fx.h"

const ww_param_info_t ww_param_info[WW_NPARAMS] = {
#define WW_X(id, name, lo, hi, def, step, glide) {#id, name, (float)(lo), (float)(hi), (float)(def), (float)(step), glide},
    WW_PARAM_LIST(WW_X)
#undef WW_X
};
const float ww_div_beats[WW_NDIV] = {0.125f, 1.f / 6, 0.25f, 1.f / 3, 0.375f, 0.5f, 2.f / 3, 0.75f, 1.f, 1.5f, 2.f, 4.f, 8.f};
const char *const ww_div_names[WW_NDIV] = {"1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2", "1 bar", "2 bars"};

/* the arp's 24 rhythms: 16 steps, bit i = step i plays (our own patterns) */
static const uint16_t ARP_RHY[24] = {
    0xFFFF, 0x5555, 0x7777, 0xEEEE, 0xDDDD, 0xBBBB, 0x6DB6, 0xB6DB, 0x5B5B, 0xEDED, 0x7575, 0xD7D7,
    0x3333, 0xCCCC, 0x9999, 0x1111, 0x8F8F, 0xF0F0, 0x0F0F, 0x7E7E, 0xAD5A, 0x56B5, 0xF77F, 0x5F5F};

/* the plugin's JP Super stack (src/Voice.h JPOFF, JPC, jpCen, jpSide) */
static const float JPOFF[6] = {-0.11002313f, -0.06288439f, -0.01952356f, 0.01991221f, 0.06216538f, 0.10745242f};
/* The JP Super detune curve: the plugin's 12-term polynomial, sampled at 513 points and read linearly. The FM-1's FPU
 * is single precision only and the polynomial loses up to 1.5 % in float; this table is within 0.0003 of it.
 * Polynomial (highest power first): 10028.7312891634, -50818.8652045924, 111363.4808729368, -138150.6761080548, 106649.6679158292, -53046.9642751875, 17019.951858008, -3425.0836591318, 404.2703938388, -24.1878824391, 0.6717417634, 0.0030115596 */
static const float JPC_TAB[513] = {
    0.00301156f, 0.004234248f, 0.005289787f, 0.006194525f, 0.006963726f, 0.007611623f, 0.008151469f, 0.008595582f,
    0.008955401f, 0.009241522f, 0.009463747f, 0.009631124f, 0.009751992f, 0.009834011f, 0.009884207f, 0.009909004f,
    0.009914261f, 0.009905302f, 0.009886948f, 0.009863549f, 0.009839011f, 0.009816825f, 0.009800093f, 0.009791551f,
    0.009793598f, 0.009808314f, 0.009837487f, 0.009882628f, 0.009944995f, 0.01002561f, 0.01012529f, 0.01024463f,
    0.01038406f, 0.01054383f, 0.01072405f, 0.01092468f, 0.01114557f, 0.01138642f, 0.01164687f, 0.01192645f,
    0.01222461f, 0.01254072f, 0.01287412f, 0.01322406f, 0.01358976f, 0.01397043f, 0.0143652f, 0.01477321f,
    0.01519358f, 0.01562541f, 0.0160678f, 0.01651985f, 0.01698065f, 0.01744932f, 0.01792496f, 0.01840673f,
    0.01889375f, 0.01938522f, 0.01988032f, 0.02037827f, 0.02087831f, 0.02137973f, 0.02188182f, 0.02238393f,
    0.02288543f, 0.02338572f, 0.02388423f, 0.02438044f, 0.02487386f, 0.02536404f, 0.02585054f, 0.02633298f,
    0.02681101f, 0.02728432f, 0.02775262f, 0.02821567f, 0.02867323f, 0.02912515f, 0.02957125f, 0.03001143f,
    0.03044558f, 0.03087365f, 0.0312956f, 0.03171142f, 0.03212113f, 0.03252478f, 0.03292242f, 0.03331414f,
    0.03370006f, 0.03408031f, 0.03445501f, 0.03482436f, 0.03518851f, 0.03554766f, 0.03590204f, 0.03625184f,
    0.03659732f, 0.0369387f, 0.03727624f, 0.03761019f, 0.03794083f, 0.03826842f, 0.03859324f, 0.03891556f,
    0.03923566f, 0.03955383f, 0.03987034f, 0.04018548f, 0.04049952f, 0.04081275f, 0.04112544f, 0.04143785f,
    0.04175025f, 0.0420629f, 0.04237605f, 0.04268996f, 0.04300485f, 0.04332096f, 0.04363851f, 0.04395772f,
    0.04427879f, 0.04460192f, 0.04492728f, 0.04525505f, 0.0455854f, 0.04591847f, 0.04625442f, 0.04659335f,
    0.04693541f, 0.04728068f, 0.04762927f, 0.04798125f, 0.0483367f, 0.04869568f, 0.04905822f, 0.04942438f,
    0.04979416f, 0.05016759f, 0.05054466f, 0.05092537f, 0.05130969f, 0.05169759f, 0.05208902f, 0.05248395f,
    0.05288229f, 0.05328399f, 0.05368896f, 0.05409711f, 0.05450835f, 0.05492257f, 0.05533964f, 0.05575947f,
    0.0561819f, 0.05660682f, 0.05703409f, 0.05746354f, 0.05789505f, 0.05832844f, 0.05876357f, 0.05920026f,
    0.05963836f, 0.0600777f, 0.0605181f, 0.06095939f, 0.0614014f, 0.06184396f, 0.06228689f, 0.06273001f,
    0.06317316f, 0.06361616f, 0.06405884f, 0.06450103f, 0.06494257f, 0.0653833f, 0.06582305f, 0.06626166f,
    0.066699f, 0.0671349f, 0.06756923f, 0.06800186f, 0.06843264f, 0.06886146f, 0.0692882f, 0.06971275f,
    0.070135f, 0.07055485f, 0.07097222f, 0.07138702f, 0.07179917f, 0.07220863f, 0.07261532f, 0.0730192f,
    0.07342022f, 0.07381837f, 0.07421361f, 0.07460594f, 0.07499535f, 0.07538185f, 0.07576546f, 0.0761462f,
    0.07652411f, 0.07689923f, 0.07727161f, 0.07764133f, 0.07800846f, 0.07837307f, 0.07873527f, 0.07909516f,
    0.07945284f, 0.07980843f, 0.08016208f, 0.08051391f, 0.08086408f, 0.08121273f, 0.08156004f, 0.08190617f,
    0.08225131f, 0.08259564f, 0.08293936f, 0.08328267f, 0.08362578f, 0.08396891f, 0.08431227f, 0.0846561f,
    0.08500063f, 0.08534609f, 0.08569274f, 0.08604082f, 0.08639059f, 0.08674229f, 0.0870962f, 0.08745256f,
    0.08781167f, 0.08817377f, 0.08853914f, 0.08890806f, 0.08928079f, 0.08965763f, 0.09003883f, 0.09042467f,
    0.09081544f, 0.0912114f, 0.09161283f, 0.09202001f, 0.0924332f, 0.09285267f, 0.09327869f, 0.09371153f,
    0.09415143f, 0.09459867f, 0.09505348f, 0.09551613f, 0.09598685f, 0.09646588f, 0.09695346f, 0.09744981f,
    0.09795515f, 0.09846971f, 0.09899368f, 0.09952728f, 0.1000707f, 0.1006241f, 0.1011877f, 0.1017617f,
    0.1023462f, 0.1029413f, 0.1035473f, 0.1041643f, 0.1047923f, 0.1054316f, 0.1060822f, 0.1067443f,
    0.1074179f, 0.1081031f, 0.1088f, 0.1095087f, 0.1102292f, 0.1109615f, 0.1117058f, 0.1124621f,
    0.1132303f, 0.1140105f, 0.1148026f, 0.1156068f, 0.1164229f, 0.1172509f, 0.1180909f, 0.1189427f,
    0.1198064f, 0.1206818f, 0.1215689f, 0.1224676f, 0.1233779f, 0.1242997f, 0.1252328f, 0.1261772f,
    0.1271327f, 0.1280993f, 0.1290768f, 0.1300652f, 0.1310642f, 0.1320737f, 0.1330937f, 0.1341239f,
    0.1351643f, 0.1362146f, 0.1372747f, 0.1383445f, 0.1394239f, 0.1405125f, 0.1416104f, 0.1427173f,
    0.1438331f, 0.1449576f, 0.1460907f, 0.1472321f, 0.1483818f, 0.1495396f, 0.1507053f, 0.1518789f,
    0.15306f, 0.1542487f, 0.1554447f, 0.1566479f, 0.1578582f, 0.1590754f, 0.1602995f, 0.1615303f,
    0.1627678f, 0.1640117f, 0.165262f, 0.1665187f, 0.1677816f, 0.1690507f, 0.1703258f, 0.171607f,
    0.1728941f, 0.1741872f, 0.1754862f, 0.1767911f, 0.1781018f, 0.1794183f, 0.1807407f, 0.1820689f,
    0.1834029f, 0.1847428f, 0.1860886f, 0.1874404f, 0.1887982f, 0.190162f, 0.1915319f, 0.1929079f,
    0.1942902f, 0.1956789f, 0.197074f, 0.1984756f, 0.1998838f, 0.2012987f, 0.2027205f, 0.2041492f,
    0.205585f, 0.207028f, 0.2084783f, 0.209936f, 0.2114013f, 0.2128743f, 0.2143551f, 0.2158439f,
    0.2173406f, 0.2188456f, 0.2203589f, 0.2218805f, 0.2234107f, 0.2249494f, 0.2264968f, 0.228053f,
    0.2296179f, 0.2311918f, 0.2327746f, 0.2343663f, 0.2359669f, 0.2375766f, 0.2391951f, 0.2408226f,
    0.2424589f, 0.244104f, 0.2457577f, 0.24742f, 0.2490906f, 0.2507695f, 0.2524564f, 0.2541511f,
    0.2558534f, 0.2575629f, 0.2592793f, 0.2610024f, 0.2627316f, 0.2644667f, 0.2662071f, 0.2679525f,
    0.2697022f, 0.2714557f, 0.2732125f, 0.2749719f, 0.2767332f, 0.2784959f, 0.2802591f, 0.2820221f,
    0.283784f, 0.2855442f, 0.2873016f, 0.2890554f, 0.2908047f, 0.2925484f, 0.2942857f, 0.2960154f,
    0.2977366f, 0.2994482f, 0.3011491f, 0.3028381f, 0.3045143f, 0.3061763f, 0.3078232f, 0.3094537f,
    0.3110667f, 0.3126612f, 0.3142359f, 0.3157897f, 0.3173217f, 0.3188307f, 0.3203157f, 0.3217758f,
    0.32321f, 0.3246175f, 0.3259975f, 0.3273493f, 0.3286723f, 0.3299659f, 0.3312299f, 0.3324638f,
    0.3336677f, 0.3348414f, 0.3359852f, 0.3370995f, 0.3381848f, 0.3392418f, 0.3402717f, 0.3412757f,
    0.3422554f, 0.3432124f, 0.3441491f, 0.3450679f, 0.3459716f, 0.3468636f, 0.3477473f, 0.3486269f,
    0.349507f, 0.3503926f, 0.3512893f, 0.3522032f, 0.3531411f, 0.3541103f, 0.3551188f, 0.3561755f,
    0.3572898f, 0.3584719f, 0.359733f, 0.361085f, 0.3625409f, 0.3641145f, 0.3658207f, 0.3676755f,
    0.3696959f, 0.3719002f, 0.374308f, 0.3769401f, 0.3798186f, 0.3829672f, 0.386411f, 0.3901766f,
    0.3942923f, 0.3987883f, 0.4036962f, 0.4090499f, 0.4148849f, 0.4212389f, 0.4281518f, 0.4356656f,
    0.4438245f, 0.4526755f, 0.4622676f, 0.4726529f, 0.4838859f, 0.496024f, 0.5091277f, 0.5232603f,
    0.5384885f, 0.5548823f, 0.572515f, 0.5914635f, 0.6118086f, 0.6336347f, 0.6570304f, 0.6820883f,
    0.7089053f, 0.7375829f, 0.7682271f, 0.8009486f, 0.8358634f, 0.8730923f, 0.9127615f, 0.9550028f,
    0.9999537f};
static float jp_curve(float x) { if (x <= 0) return JPC_TAB[0]; if (x >= 1) return JPC_TAB[512]; const float t = x * 512.f; const int i = (int)t; return JPC_TAB[i] + (JPC_TAB[i + 1] - JPC_TAB[i]) * (t - (float)i); }
static float jp_cen(float m) { return -0.55366f * m + 0.99785f; }
static float jp_side(float m) { return -0.73764f * m * m + 1.2841f * m + 0.044372f; }

static uint32_t rnd32(uint32_t *s) { uint32_t x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static float rnd_bi(uint32_t *s) { return (float)(rnd32(s) >> 8) * (2.f / 16777216.f) - 1.f; }

int ww_param_by_key(const char *key)
{
    for (int i = 0; i < WW_NPARAMS; i++) {
        const char *a = ww_param_info[i].key, *b = key;
        while (*a && *a == *b) { a++; b++; }
        if (!*a && !*b) return i;
    }
    return -1;
}

/* ------------------------------------------------------------------ glides */
static void glide_set(ww_glide_t *g, float v, float blocks)
{
    g->target = v;
    g->left = (int)(blocks + 0.5f);
    if (g->left < 1) { g->cur = v; g->left = 0; g->step = 0; return; }
    g->step = (v - g->cur) / (float)g->left;
}
static void glide_jump(ww_glide_t *g, float v) { g->cur = g->target = v; g->step = 0; g->left = 0; }
static float glide_tick(ww_glide_t *g)
{
    if (g->left > 0) { g->cur += g->step; if (--g->left == 0) g->cur = g->target; }
    return g->cur;
}
#define P(id) (e->p[WW_P_##id])
#define G(id) (e->gl[WW_P_##id].cur)

/* ------------------------------------------------------------------ envelopes (the plugin's digital ADSR, Env.tick) */
static float curve_g(float x, float k)
{
    if (k > -1e-3f && k < 1e-3f) return x;
    return (1.f - ww_exp(-k * x)) / (1.f - ww_exp(-k));
}
static void env_on(ww_env_t *v) { v->a0 = v->st == 0 ? 0.f : v->v; v->st = 1; v->x = 0; }
static void env_off(ww_env_t *v) { if (v->st != 0 && v->st != 5) { v->st = 5; v->x = 0; v->v0 = v->v; } }
static float env_tick(ww_env_t *v, float dt, float a, float h, float d, float s, float r, float ca, float c)
{
    switch (v->st) {
    case 1: v->x += dt * 1000.f / a; if (v->x >= 1) { v->x = 0; v->v = 1; v->st = h > 0 ? 2 : 3; } else v->v = v->a0 + (1 - v->a0) * curve_g(v->x, ca * 5); break;
    case 2: v->x += dt * 1000.f / h; v->v = 1; if (v->x >= 1) { v->x = 0; v->st = 3; } break;
    case 3: v->x += dt * 1000.f / d; if (v->x >= 1) { v->x = 1; v->st = 4; v->v = s; } else v->v = s + (1 - s) * (1 - curve_g(v->x, -c * 5)); break;
    case 4: v->v = s; break;
    case 5: v->x += dt * 1000.f / r; if (v->x >= 1) { v->v = 0; v->st = 0; } else v->v = v->v0 * (1 - curve_g(v->x, -c * 5)); break;
    default: v->v = 0;
    }
    return v->v;
}

/* ------------------------------------------------------------------ LFOs */
static float sin_turn(float p)          /* sin(2 pi p), p in 0..1 */
{
    const float x = p * 4.f;
    if (x < 1) return ww_sin_q(x * 1.5707963f);
    if (x < 2) return ww_sin_q((2 - x) * 1.5707963f);
    if (x < 3) return -ww_sin_q((x - 2) * 1.5707963f);
    return -ww_sin_q((4 - x) * 1.5707963f);
}
static float lfo_tick(ww_lfo_t *l, float rate, int shape, float dt, float fade_ms)
{
    l->ph += rate * dt;
    if (l->ph >= 1) { l->ph -= (float)(int)l->ph; l->a = l->b; l->b = rnd_bi(&l->seed); }
    const float p = l->ph;
    float v;
    switch (shape) {
    case 0: v = sin_turn(p); break;
    case 1: v = p < .5f ? 4 * p - 1 : 3 - 4 * p; break;
    case 2: v = 2 * p - 1; break;
    case 3: v = 1 - 2 * p; break;
    case 4: v = p < .5f ? 1.f : -1.f; break;
    case 5: v = l->a; break;
    default: { const float t = (1 - sin_turn(p * .5f + .25f)) * .5f; v = l->a * (1 - t) + l->b * t; }
    }
    if (fade_ms > 0) { l->fade += dt * 1000.f / fade_ms; if (l->fade > 1) l->fade = 1; v *= l->fade; }
    return l->out = v;
}
static float lfo_rate(const ww_engine_t *e, int which)
{
    const int sync = (int)(which ? P(L2SYNC) : P(L1SYNC));
    if (sync <= 0) return which ? P(L2RATE) : P(L1RATE);
    return P(TEMPO) / 60.f / ww_div_beats[sync - 1];
}

/* ------------------------------------------------------------------ setup */
void ww_reset_params(ww_engine_t *e)
{
    for (int i = 0; i < WW_NPARAMS; i++) { e->p[i] = ww_param_info[i].def; glide_jump(&e->gl[i], e->p[i]); }
    e->table_want = 0;
}

void ww_init(ww_engine_t *e, float sr)
{
    uint8_t *b = (uint8_t *)e;
    for (unsigned i = 0; i < sizeof *e; i++) b[i] = 0;
    e->sr = sr;
    e->rng = 0x9E3779B9u;
    e->arp.rng = 0x1234567u;
    e->glfo[0].seed = 0xABCDEFu; e->glfo[1].seed = 0x13579BDu;
    ww_reset_params(e);
    for (int i = 0; i < WW_SLOTS; i++) { ww_filter_reset(&e->v[i].filt); e->v[i].lfo[0].seed = 0x51ED27u + i; e->v[i].lfo[1].seed = 0x2468ACEu + i; }
    ww_table_build(0);
    e->table_have = e->table_want = 0; e->tgain = 1;
    ww_frame_build(0, 0, 0); e->b_tab[0] = 0; e->b_pos[0] = 0; e->b_tab[1] = -1; e->b_pos[1] = -1; e->b_side = 0; e->b_w = 0;
    e->fx = ww_fx_instance();
    ww_fx_init(e->fx, sr);
    e->last_pitch = -1;
}

static float bpos_q(float p) { return (float)(int)(p * 124.f + .5f) / 124.f; }   /* B's position in quarter frames */
void ww_service(ww_engine_t *e)
{
    /* oscillator B: once a crossfade has finished, build what the knobs ask into the other buffer and fade to it */
    const int bt = (int)P(BTABLE); const float bp = bpos_q(P(BPOS));
    if (e->b_w == (float)e->b_side && (e->b_tab[e->b_side] != bt || e->b_pos[e->b_side] != bp)) {
        const int o = 1 - e->b_side;
        ww_frame_build(bt, bp, o); e->b_tab[o] = bt; e->b_pos[o] = bp; e->b_side = o;
    }
    if (!e->build_ready) return;
    const int want = e->table_want;
    ww_table_build(want);
    e->table_have = want;
    e->build_ready = 0;
}

void ww_set_param(ww_engine_t *e, int id, float v)
{
    if (id < 0 || id >= WW_NPARAMS) return;
    const ww_param_info_t *pi = &ww_param_info[id];
    if (v < pi->lo) v = pi->lo;
    if (v > pi->hi) v = pi->hi;
    if (pi->step >= 1) v = (float)(int)(v + (v >= 0 ? 0.5f : -0.5f));
    if (id == WW_P_TABLE) { if (v > ww_num_tables - 1) v = (float)(ww_num_tables - 1); e->table_want = (int)v; }
    if (id == WW_P_ARP && v < 0.5f && e->p[id] >= 0.5f) {   /* arp off: let go of its notes */
        if (e->arp.gate_open) ww_note_off(e, e->arp.note);
        e->arp.gate_open = 0; e->arp.nheld = 0;
    }
    e->p[id] = v;
    if (pi->glide) glide_set(&e->gl[id], v, WW_GLIDE_MS * 0.001f * e->sr / WW_BLOCK);
    else glide_jump(&e->gl[id], v);
}
float ww_get_param(const ww_engine_t *e, int id) { return (id >= 0 && id < WW_NPARAMS) ? e->p[id] : 0.f; }
static void wheel_set(ww_engine_t *e, ww_glide_t *g, float v) { glide_set(g, v, WW_WHEEL_MS * 0.001f * e->sr / WW_BLOCK); }
void ww_bend(ww_engine_t *e, float a) { wheel_set(e, &e->bend, ww_clampf(a, -1, 1)); }
void ww_mod_wheel(ww_engine_t *e, float a) { wheel_set(e, &e->wheel, ww_clampf(a, 0, 1)); }
void ww_pressure(ww_engine_t *e, float a) { wheel_set(e, &e->pressure, ww_clampf(a, 0, 1)); }

/* ------------------------------------------------------------------ voices */
static void voice_fade(ww_engine_t *e, ww_voice_t *v)
{
    v->state = 2;
    v->fade_step = 1.f / (WW_FADE_MS * 0.001f * e->sr);
}
static int playing(const ww_engine_t *e) { int n = 0; for (int i = 0; i < WW_SLOTS; i++) n += e->v[i].state == 1; return n; }
int ww_active_voices(const ww_engine_t *e) { int n = 0; for (int i = 0; i < WW_SLOTS; i++) n += e->v[i].state != 0; return n; }

static float note_pitch(const ww_engine_t *e, int note) { return (float)note + P(OCT) * 12 + P(SEMI) + P(FINE) * .01f; }

/* ------------------------------------------------------------------ the CPU budget (see WW_CPU_BUDGET) */
static int osc_cost(int n) { return n <= 0 ? 0 : n <= 2 ? n * WW_COST_OSC_HQ : 2 * WW_COST_OSC_HQ + (n - 2) * WW_COST_OSC; }
static int voice_cost(const ww_engine_t *e, const ww_voice_t *v, int na, int nb)
{
    return WW_COST_NOTE + ((int)P(FTYPE) ? WW_COST_FILT : 0) + osc_cost(na) + osc_cost(nb);
}
/* what the FX chain costs now (measured per block on the device, scaled where the cost scales) */
static int fx_cost(const ww_engine_t *e)
{
    int c = 0;
    if (P(LOWCUT) > 20.5f || P(EQLO) != 0 || P(EQMID) != 0 || P(EQHI) != 0) c += 112;
    if (P(DRV) > 0) c += 300;
    if (P(CHMIX) > 0) c += 268;
    if (P(DLMIX) > 0) c += 149;
    if (P(RVMIX) > 0) c += 510;
    if (P(DSAMT) > 0) c += (int)(60.f * (P(DSAMT) * 16.f + 1.f));
    if (P(OPTO) >= .5f) c += 60;
    if (P(OTT) > 0) c += 398;
    if (P(MB) >= .5f) c += 586;
    if (P(CLIP) > 0) c += 220;
    return c;
}
static int voices_cost(const ww_engine_t *e, const ww_voice_t *skip)
{
    int c = 0;
    for (int i = 0; i < WW_SLOTS; i++) { const ww_voice_t *o = &e->v[i]; if (o != skip && o->state == 1) c += voice_cost(e, o, o->nu > o->capa ? o->nu : o->capa, o->nb > o->capb ? o->nb : o->capb); }
    return c;
}
int ww_cpu_estimate(const ww_engine_t *e) { return WW_COST_IDLE + fx_cost(e) + voices_cost(e, 0); }

static ww_voice_t *voice_start(ww_engine_t *e, int note, float vel, float start)
{
    while (playing(e) >= (int)P(POLY)) {               /* steal: released voices first, then the oldest */
        ww_voice_t *old = 0;
        for (int i = 0; i < WW_SLOTS; i++) {
            ww_voice_t *v = &e->v[i];
            if (v->state != 1) continue;
            if (!old || (v->gate < old->gate) || (v->gate == old->gate && v->age < old->age)) old = v;
        }
        if (!old) break;
        voice_fade(e, old);
    }
    ww_voice_t *v = 0;
    for (int i = 0; i < WW_SLOTS && !v; i++) if (e->v[i].state == 0) v = &e->v[i];
    if (!v) {                                           /* every slot busy fading: take the quietest fade */
        for (int i = 0; i < WW_SLOTS; i++) if (e->v[i].state == 2 && (!v || e->v[i].fade < v->fade)) v = &e->v[i];
        if (!v) return 0;
    }
    v->state = 1; v->note = note; v->gate = 1; v->vel = vel; v->age = ++e->clock; v->rnd = rnd_bi(&e->rng);
    v->env.st = 0; v->env.v = start; env_on(&v->env); v->env.a0 = start;
    v->env2.st = 0; v->env2.v = 0; env_on(&v->env2);
    { const float vs = P(VELSENS); v->amp = start * ((1 - vs) + vs * vel); }   /* the gain starts where the old note was */
    v->fade = 1; v->fade_step = 0;
    v->pitch_to = note_pitch(e, note);
    v->pitch = (P(GLIDE) > 0 && e->last_pitch >= 0) ? e->last_pitch : v->pitch_to;
    e->last_pitch = v->pitch_to;
    v->pos = ww_clampf(G(POS), 0, 1);
    v->hp_z[0] = v->hp_z[1] = v->hp_z[2] = v->hp_z[3] = 0;
    ww_filter_reset(&v->filt);
    const float rnd = P(RND);
    for (int u = 0; u < WW_MAX_OSC; u++) {
        v->ph[u] = (uint32_t)((float)(rnd32(&e->rng) >> 8) * rnd) << 8;
        v->sph[u] = 0; v->wx[u] = 0; v->pend[u] = 0;
    }
    v->subph = 0;
    v->dive_ms = 0;
    v->nseed = rnd32(&e->rng) | 1u; v->nz_x[0] = v->nz_x[1] = v->nz_y[0] = v->nz_y[1] = 0;
    /* the CPU budget: this note gets what the others leave (A and B in proportion, at least one voice each); if not even
     * that fits, the oldest notes give way, as when the Voices limit is reached */
    {
        const int ra = (int)P(UNI), rb = P(BON) >= .5f ? (int)P(BUNI) : 0;
        int left = WW_CPU_BUDGET - WW_COST_IDLE - fx_cost(e) - voices_cost(e, v);
        while (left < voice_cost(e, v, 1, rb ? 1 : 0)) {
            ww_voice_t *old = 0;
            for (int i = 0; i < WW_SLOTS; i++) { ww_voice_t *o = &e->v[i]; if (o != v && o->state == 1 && (!old || o->age < old->age)) old = o; }
            if (!old) break;
            voice_fade(e, old);                       /* a fading voice is not counted: its 6 ms fit in the margin */
            left = WW_CPU_BUDGET - WW_COST_IDLE - fx_cost(e) - voices_cost(e, v);
        }
        int na = ra, nb = rb;
        while ((na > 1 || nb > 1) && voice_cost(e, v, na, nb) > left) { if (na * (rb ? rb : 1) >= nb * ra && na > 1) na--; else if (nb > 1) nb--; else na--; }
        v->capa = na; v->capb = nb;
    }
    v->nu = 0; v->nb = 0;
    for (int k = 0; k < 2; k++) {
        const int retrig = (int)(k ? P(L2RETRIG) : P(L1RETRIG));
        if (retrig) { v->lfo[k].ph = 0; v->lrate[k] = 0; v->lfo[k].fade = 0; v->lfo[k].a = rnd_bi(&v->lfo[k].seed); v->lfo[k].b = rnd_bi(&v->lfo[k].seed); }
    }
    return v;
}

static ww_voice_t *mono_voice(ww_engine_t *e)
{
    ww_voice_t *best = 0;
    for (int i = 0; i < WW_SLOTS; i++) if (e->v[i].state == 1 && (!best || e->v[i].age > best->age)) best = &e->v[i];
    return best;
}

static void play_on(ww_engine_t *e, int note, float vel)
{
    const int mode = (int)P(VMODE);
    if (mode > 0) {                                     /* mono or legato: one voice, last note wins */
        ww_voice_t *v = mono_voice(e);
        if (v) {
            const int legato = mode == 2 && v->gate;
            v->note = note; v->vel = vel; v->gate = 1;
            v->pitch_to = note_pitch(e, note);
            if (P(GLIDE) <= 0) v->pitch = v->pitch_to;
            e->last_pitch = v->pitch_to;
            if (!legato) { env_on(&v->env); env_on(&v->env2); }
            return;
        }
        voice_start(e, note, vel, 0);
        return;
    }
    float start = 0;                                    /* a repeated note: the new voice starts where the old one is */
    for (int i = 0; i < WW_SLOTS; i++) {
        ww_voice_t *v = &e->v[i];
        if (v->state == 1 && v->note == note) { start = v->env.v; voice_fade(e, v); }
    }
    voice_start(e, note, vel, start);
}

static void play_off(ww_engine_t *e, int note)
{
    if ((int)P(VMODE) > 0) {
        ww_voice_t *v = mono_voice(e);
        if (!v || v->note != note) return;
        if (e->nmono > 0) {                             /* back to the key still held */
            const int back = e->mono_stack[e->nmono - 1];
            v->note = back; v->pitch_to = note_pitch(e, back);
            if (P(GLIDE) <= 0) v->pitch = v->pitch_to;
            return;
        }
        v->gate = 0; env_off(&v->env); env_off(&v->env2);
        return;
    }
    for (int i = 0; i < WW_SLOTS; i++) {
        ww_voice_t *v = &e->v[i];
        if (v->state == 1 && v->note == note && v->gate) { v->gate = 0; env_off(&v->env); env_off(&v->env2); }
    }
}

static void list_remove(int *list, int *n, int note)
{
    for (int i = 0; i < *n; i++) if (list[i] == note) { for (int j = i; j + 1 < *n; j++) list[j] = list[j + 1]; (*n)--; i--; }
}
static void list_add(int *list, int *n, int note) { list_remove(list, n, note); if (*n < 16) list[(*n)++] = note; }

void ww_note_on(ww_engine_t *e, int note, float vel)
{
    if (P(ARP) >= .5f) {
        if (P(ARPLATCH) >= .5f && e->nkeys == 0) e->arp.nheld = 0;   /* latch: a new chord replaces the held one */
        list_add(e->keys_down, &e->nkeys, note);
        if (e->arp.nheld == 0) { e->arp.step = 0; e->arp.phase = 1e9f; }   /* start on the next block */
        list_add(e->arp.held, &e->arp.nheld, note);
        return;
    }
    list_add(e->keys_down, &e->nkeys, note);
    list_add(e->mono_stack, &e->nmono, note);
    play_on(e, note, vel);
}

void ww_note_off(ww_engine_t *e, int note)
{
    list_remove(e->keys_down, &e->nkeys, note);
    if (P(ARP) >= .5f) {
        if (P(ARPLATCH) < .5f) list_remove(e->arp.held, &e->arp.nheld, note);
        return;
    }
    list_remove(e->mono_stack, &e->nmono, note);
    play_off(e, note);
}
void ww_all_off(ww_engine_t *e)
{
    for (int i = 0; i < WW_SLOTS; i++) if (e->v[i].state == 1) voice_fade(e, &e->v[i]);
    e->nmono = e->nkeys = 0; e->arp.nheld = 0; e->arp.gate_open = 0;
}

/* ------------------------------------------------------------------ arp */
static int arp_pick(ww_engine_t *e, int *out)        /* the note(s) for this step; returns how many */
{
    ww_arp_t *a = &e->arp;
    int base[16], n = a->nheld;
    if (n <= 0) return 0;
    const int ord = (int)P(ARPORD), octs = (int)P(ARPOCT);
    for (int i = 0; i < n; i++) base[i] = a->held[i];
    if (ord != 4)                                       /* sorted low to high, except As played */
        for (int i = 1; i < n; i++) for (int j = i; j > 0 && base[j] < base[j - 1]; j--) { int t = base[j]; base[j] = base[j - 1]; base[j - 1] = t; }
    int seq[64], m = 0;
    for (int o = 0; o < octs; o++) for (int i = 0; i < n && m < 64; i++) seq[m++] = base[i] + 12 * o;
    if (ord == 6) { int k = 0; for (int i = 0; i < m && k < 8; i++) out[k++] = seq[i]; return k; }
    const int s = a->step;
    int idx = 0;
    switch (ord) {
    case 0: case 4: idx = s % m; break;
    case 1: idx = m - 1 - s % m; break;
    case 2: { const int c = m > 1 ? 2 * m - 2 : 1, k = s % c; idx = k < m ? k : c - k; break; }
    case 3: { const int c = m > 1 ? 2 * m - 2 : 1, k = s % c; idx = m - 1 - (k < m ? k : c - k); break; }
    case 5: idx = (int)(rnd32(&a->rng) % (uint32_t)m); break;
    case 7: idx = (s / 2) % m; break;
    case 8: { const int k = s % m; idx = (k & 1) ? m - 1 - k / 2 : k / 2; break; }
    case 9: { const int k = s % m, mid = (m - 1) / 2; idx = (k & 1) ? mid + (k + 1) / 2 : mid - k / 2; if (idx < 0) idx = 0; if (idx >= m) idx = m - 1; break; }
    case 10: { const int k = s % (2 * (m > 1 ? m - 1 : 1)); idx = (k & 1) ? m - 1 : (k / 2) % (m > 1 ? m - 1 : 1); break; }
    case 11: { const int k = s % (2 * (m > 1 ? m - 1 : 1)); idx = (k & 1) ? 1 + (k / 2) % (m > 1 ? m - 1 : 1) : 0; if (idx >= m) idx = m - 1; break; }
    }
    out[0] = seq[idx];
    return 1;
}

static int arp_notes[8], arp_nnotes;
static void arp_block(ww_engine_t *e, float beats)
{
    ww_arp_t *a = &e->arp;
    if (P(ARP) < .5f) return;
    if (a->nheld == 0) { if (a->gate_open) { for (int i = 0; i < arp_nnotes; i++) play_off(e, arp_notes[i]); a->gate_open = 0; } return; }
    const float len = ww_div_beats[(int)P(ARPDIV)];
    const float sw = P(ARPSWING), this_len = len * ((a->step & 1) ? 1 - sw : 1 + sw);
    a->phase += beats;
    if (a->gate_open && a->phase >= this_len * P(ARPGATE)) {
        for (int i = 0; i < arp_nnotes; i++) play_off(e, arp_notes[i]);
        a->gate_open = 0;
    }
    if (a->phase >= this_len) {
        if (a->phase > 1e8f) a->phase = 0; else a->phase -= this_len;
        if (a->gate_open) { for (int i = 0; i < arp_nnotes; i++) play_off(e, arp_notes[i]); a->gate_open = 0; }
        if (ARP_RHY[(int)P(ARPRHY)] & (1u << (a->step & 15))) {
            arp_nnotes = arp_pick(e, arp_notes);
            for (int i = 0; i < arp_nnotes; i++) play_on(e, arp_notes[i], .85f);
            a->gate_open = arp_nnotes > 0; a->note = arp_notes[0];
        }
        a->step++;
    }
}

/* ------------------------------------------------------------------ unison (the plugin's laws) */
/* one oscillator layer's unison: phase increments, pans and gains of voices u0..u0+nu-1; returns the fastest frequency */
static float layer_unison(ww_engine_t *e, ww_voice_t *v, int u0, int nu, float base, float ud, float ub, float usp, float pan, float level, float warpf)
{
    static const int sm3[8] = {0, -12, 12, 0, 12, -12, 0, 12}, sm4[8] = {0, 7, 12, 0, 7, 12, 0, 7}, sm5[8] = {0, 3, 7, 12, 0, 3, 7, 12};
    const int us = (int)P(UMODE);
    const float maxc = ww_pow(ud, 1.6f) * 120.f;
    float gg[WW_MAX_UNI], pl[WW_MAX_UNI], gsum = 0, fmax = 0;
    for (int k = 0; k < nu; k++) {
        const float xx = nu > 1 ? ((float)k / (float)(nu - 1)) * 2 - 1 : 0;
        float cents = 0, semi = 0, gain = 1;
        if (us == 0) cents = xx * maxc;
        else if (us == 1) { const float ax = xx < 0 ? -xx : xx; cents = (xx > 0 ? 1.f : xx < 0 ? -1.f : 0.f) * ww_pow(ax, 1.35f) * maxc; gain = ax > .01f ? .15f + .85f * ub : 1; }
        else if (us == 2) {
            if (k > 0 && nu > 1) {
                const float sx = nu > 2 ? ((float)k - 1.f) / (float)(nu - 2) * 5 : 2.5f; int i = (int)sx; if (i > 4) i = 4;
                const float f = sx - (float)i, off = JPOFF[i] + (JPOFF[i + 1] - JPOFF[i]) * f;
                float r = 1 + jp_curve(ud) * off; if (r < .5f) r = .5f;
                cents = 1200.f * ww_log2(r); gain = jp_side(ub) / jp_cen(ub);
            }
        }
        else if (us == 3) { semi = (float)sm3[k & 7]; cents = (k % 2 ? -1.f : 1.f) * maxc * .12f; }
        else if (us == 4) { semi = (float)sm4[k & 7]; cents = (k % 2 ? -1.f : 1.f) * maxc * .12f; }
        else { semi = (float)sm5[k & 7]; cents = (k % 2 ? -1.f : 1.f) * maxc * .12f; }
        const float f = ww_mtof(base + semi + cents * .01f);
        if (f > fmax) fmax = f;
        float inc = f / e->sr; if (inc > 0.49f) inc = 0.49f;
        v->inc[u0 + k] = (uint32_t)(inc * 4294967296.0f);
        float sinc = inc * (1.f + 7.f * warpf); if (sinc > 0.49f) sinc = 0.49f;
        v->sinc[u0 + k] = (uint32_t)(sinc * 4294967296.0f);
        gg[k] = gain; gsum += gain * gain;
        const float xp = us == 2 ? (k == 0 || nu < 2 ? 0 : (nu > 2 ? (((float)k - 1.f) / (float)(nu - 2)) * 2 - 1 : 0)) : xx;
        pl[k] = ww_clampf(.5f + (ww_clampf(xp * usp + pan, -1, 1) * .5f) * 0.999f, 0, 1);
    }
    const float nrm = level / (gsum > 0 ? ww_exp2(0.5f * ww_log2(gsum)) : 1.f);
    for (int k = 0; k < nu; k++) {
        const float a = pl[k] * 1.5707963268f;
        v->gl[u0 + k] = ww_cos_q(a) * gg[k] * nrm;
        v->gr[u0 + k] = ww_sin_q(a) * gg[k] * nrm;
    }
    return fmax;
}

/* the table level: harmonics under Nyquist for the fastest voice, and for the sync slave or the bend's steepest part */
static int table_level(const ww_engine_t *e, float fmax, float warpf)
{
    const int warp = (int)P(WARP);
    float speed = 1.f;
    if (warp == 3) speed = 1.f + 7.f * warpf;
    else if (warp == 1) { const float m = .5f + .45f * warpf; speed = .5f / (1.f - m); if (speed > 4) speed = 4; }
    else if (warp == 4 || warp == 5) speed = 1.f + 3.f * warpf;   /* fold and clip make new harmonics: feed them fewer */
    const float maxh = e->sr * 0.5f / ((fmax > 1 ? fmax : 1) * speed);
    int lev = 0;
    while (lev < WW_NLEV - 1 && (float)(256 >> lev) > maxh) lev++;
    return lev;
}

/* both layers; na, nb: the voices this block (inside the budget) */
static void voice_unison(ww_engine_t *e, ww_voice_t *v, int na, int nb, float pitch, float ud, float ub, float usp, float pan, float warpf, float budb)
{
    const float fa = layer_unison(e, v, 0, na, pitch, ud, ub, usp, pan, 1.f, warpf);
    v->nu = na; v->level = table_level(e, fa, warpf);
    v->nb = nb;
    if (nb > 0) {
        const float pb = pitch + P(BOCT) * 12 + P(BSEMI) + P(BFINE) * .01f;
        const float fb = layer_unison(e, v, na, nb, pb, budb, ub, usp, ww_clampf(pan + G(BPAN), -1, 1), G(BLEVEL) / (G(LEVEL) > .001f ? G(LEVEL) : .001f), warpf);
        v->levelb = table_level(e, fb, warpf);
    }
}

/* ------------------------------------------------------------------ the table read */
static inline float hread(const int16_t *A, const int16_t *B, uint32_t p, int sh, int fsh, int32_t w)
{
    const uint32_t ix = p >> sh;
    const int32_t t = (int32_t)((p >> fsh) & 0x7FFF) >> 2;          /* Q13 */
    const int16_t *pa = A + ix, *pb = B + ix;
    const int32_t xm = (pa[-1] + (((pb[-1] - pa[-1]) * w) >> 15)) >> 1;
    const int32_t x0 = (pa[0] + (((pb[0] - pa[0]) * w) >> 15)) >> 1;
    const int32_t x1 = (pa[1] + (((pb[1] - pa[1]) * w) >> 15)) >> 1;
    const int32_t x2 = (pa[2] + (((pb[2] - pa[2]) * w) >> 15)) >> 1;
    const int32_t c1 = (x1 - xm) >> 1;
    const int32_t c2 = xm - ((5 * x0) >> 1) + 2 * x1 - (x2 >> 1);
    const int32_t c3 = ((x2 - xm) >> 1) + ((3 * (x0 - x1)) >> 1);
    return (float)((x0 + ((((((c3 * t) >> 13) + c2) * t >> 13) + c1) * t >> 13)) << 1);
}
/* linear read, for the levels sampled 8 and 16 times over (1 and up): their images sit as low as Hermite's at level 0 */
static inline float lread(const int16_t *A, const int16_t *B, uint32_t p, int sh, int fsh, int32_t w)
{
    const uint32_t ix = p >> sh;
    const int32_t t = (int32_t)((p >> fsh) & 0x7FFF) >> 2;          /* Q13 */
    const int16_t *pa = A + ix, *pb = B + ix;
    const int32_t x0 = pa[0] + (((pb[0] - pa[0]) * w) >> 15);
    const int32_t x1 = pa[1] + (((pb[1] - pa[1]) * w) >> 15);
    return (float)(x0 + (((x1 - x0) * t) >> 13));
}
/* fold and clip with first-order antiderivative anti-aliasing */
static float fold_f(float x) { float u = (x + 1) * .25f; u -= (float)(int)u; if (u < 0) u += 1; return 1 - 4 * (u > .5f ? u - .5f : .5f - u); }
static float fold_F(float x) { float u = (x + 1) * .25f; u -= (float)(int)u; if (u < 0) u += 1; return u < .5f ? 4 * (2 * u * u - u) : 4 * (3 * u - 2 * u * u) - 4; }
static float clip_f(float x) { return x > 1 ? 1 : x < -1 ? -1 : x; }
static float clip_F(float x) { const float a = x < 0 ? -x : x; return a <= 1 ? x * x * .5f : a - .5f; }
static float adaa(float x, float *xp, float (*f)(float), float (*F)(float))
{
    const float d = x - *xp;
    const float y = (d > 1e-4f || d < -1e-4f) ? (F(x) - F(*xp)) / d : f((x + *xp) * .5f);
    *xp = x;
    return y;
}

/* ------------------------------------------------------------------ render */
#ifndef LIN_FROM
#define LIN_FROM 1        /* from this table level (8x and more over the top harmonic) the side unison voices read linearly */
#endif
#ifndef WW_HQ_VOICES
#define WW_HQ_VOICES 2    /* per layer, the first voices (the centre and the next) always read with Hermite */
#endif
/* one layer's frames and table level for this block */
typedef struct { const int16_t *A, *B; int sh, fsh, lin; int32_t w, dw; } osc_layer_t;
static void layer_frames(osc_layer_t *L, float pos0, float pos1, int lev)
{
    const float fi0 = pos0 * (WW_FRAMES - 1), fi1 = pos1 * (WW_FRAMES - 1);
    int f1 = (int)fi1; if (f1 > WW_FRAMES - 2) f1 = WW_FRAMES - 2;
    int32_t w1 = (int32_t)((fi1 - (float)f1) * 32767.f), w0 = (int32_t)((fi0 - (float)f1) * 32767.f);
    if (w0 < 0 || w0 > 32767) w0 = w1;
    L->w = w0; L->dw = (w1 - w0) / WW_BLOCK;
    const int16_t *fr0 = ww_ram + (uint32_t)f1 * WW_FRAME_STRIDE, *fr1 = fr0 + WW_FRAME_STRIDE;
    const int size = ww_lev_size[lev];
    int bits = 0; while ((1 << bits) < size) bits++;
    L->sh = 32 - bits; L->fsh = 17 - bits; L->lin = lev >= LIN_FROM;
    L->A = fr0 + ww_lev_off[lev]; L->B = fr1 + ww_lev_off[lev];
}

/* oscillator B: its two frame buffers, crossfaded by w */
static void layer_bframes(osc_layer_t *L, float w0, float w1, int lev)
{
    const int32_t a = (int32_t)(w0 * 32767.f), b = (int32_t)(w1 * 32767.f);
    L->w = a; L->dw = (b - a) / WW_BLOCK;
    const int size = ww_lev_size[lev];
    int bits = 0; while ((1 << bits) < size) bits++;
    L->sh = 32 - bits; L->fsh = 17 - bits; L->lin = lev >= LIN_FROM;
    L->A = ww_bram[0] + ww_lev_off[lev]; L->B = ww_bram[1] + ww_lev_off[lev];
}

typedef struct { int warp; float g, mk; uint32_t pwd; float bm, og; } osc_warp_t;

/* one unison voice's next sample, warped */
static inline float osc_sample(ww_voice_t *v, int u, int hq, const osc_layer_t *L, const osc_warp_t *W)
{
    const int16_t *A = L->A, *B = L->B; const int sh = L->sh, fsh = L->fsh; const int32_t w = L->w;
    const uint32_t p = v->ph[u] += v->inc[u];
    float y;
    switch (W->warp) {
    case 1: {                                   /* bend: the wave's middle moves */
        const float x = (float)p * 2.3283064e-10f;
        const float m = x < W->bm ? x * (.5f / W->bm) : .5f + (x - W->bm) * (.5f / (1 - W->bm));
        y = hread(A, B, (uint32_t)(m * 4294967040.0f), sh, fsh, w);
        break; }
    case 2:                                     /* PWM: the wave minus itself, shifted */
        y = (hread(A, B, p, sh, fsh, w) - hread(A, B, p + W->pwd, sh, fsh, w)) * .5f;
        break;
    case 3: {                                   /* sync: a faster slave restarted by the note, with polyBLEP */
        const uint32_t sp_prev = v->sph[u];
        if (p < v->inc[u]) {                    /* the master wrapped inside this sample */
            const float x = (float)p / (float)v->inc[u];
            const float before = hread(A, B, sp_prev + (uint32_t)((1 - x) * (float)v->sinc[u]), sh, fsh, w);
            const float after = hread(A, B, 0, sh, fsh, w);
            const float h = after - before;
            v->sph[u] = (uint32_t)(x * (float)v->sinc[u]);
            v->pend[u] += h * .5f * x * x;
            y = hread(A, B, v->sph[u], sh, fsh, w) + h * .5f * (2 * x - x * x - 1);
        } else {
            v->sph[u] += v->sinc[u];
            y = hread(A, B, v->sph[u], sh, fsh, w);
        }
        const float out = v->pend[u];          /* one sample late, so the step before can be fixed */
        v->pend[u] = y; y = out;
        break; }
    default: y = (L->lin && !hq) ? lread(A, B, p, sh, fsh, w) : hread(A, B, p, sh, fsh, w);
    }
    if (W->warp == 4) y = adaa(y * W->og * W->g * 2.f, &v->wx[u], fold_f, fold_F) * W->mk / (W->og * 2.f);
    else if (W->warp == 5) y = adaa(y * W->og * W->g * 2.f, &v->wx[u], clip_f, clip_F) * W->mk / (W->og * 2.f);
    return y;
}

static void render_block(ww_engine_t *e, float *L, float *R)
{
    const float dt = WW_BLOCK / e->sr;
    for (int i = 0; i < WW_BLOCK; i++) L[i] = R[i] = 0;
    for (int i = 0; i < WW_NPARAMS; i++) if (ww_param_info[i].glide) glide_tick(&e->gl[i]);
    const float bend = glide_tick(&e->bend), wheel = glide_tick(&e->wheel), press = glide_tick(&e->pressure);
    arp_block(e, dt * P(TEMPO) / 60.f);

    /* the free-running LFOs */
    const float r1 = lfo_rate(e, 0), r2 = lfo_rate(e, 1);
    lfo_tick(&e->glfo[0], r1, (int)P(L1SHAPE), dt, 0);
    lfo_tick(&e->glfo[1], r2, (int)P(L2SHAPE), dt, 0);

    /* a table change: fade out, wait for ww_service, fade back in */
    const float tstep = 1.f / (WW_FADE_MS * 0.001f * e->sr);
    float tg = e->tgain, tdg;
    if (e->table_want != e->table_have && !e->build_ready) { tdg = -tstep; if (tg <= 0) { tg = 0; e->build_ready = 1; } }
    else if (e->table_want == e->table_have) tdg = tstep;
    else tdg = 0;

    const float base_shift = bend * P(BENDR);
    const int warp = (int)P(WARP), ftype = (int)P(FTYPE);
    const float glide_ms = P(GLIDE);

    /* oscillator B's buffer crossfade (10 ms) */
    const float bw0 = e->b_w;
    { const float st = WW_BLOCK / (0.010f * e->sr); if (e->b_w < (float)e->b_side) { e->b_w += st; if (e->b_w > 1) e->b_w = 1; } else if (e->b_w > (float)e->b_side) { e->b_w -= st; if (e->b_w < 0) e->b_w = 0; } }
    const float bw1 = e->b_w;
    int cpu_left = WW_CPU_BUDGET - ww_cpu_estimate(e);   /* what is left of the CPU budget, for voices that grow */
    for (int vi = 0; vi < WW_SLOTS; vi++) {
        ww_voice_t *v = &e->v[vi];
        if (!v->state) continue;
        /* envelopes */
        const float ev = env_tick(&v->env, dt, P(ATK), P(HOLD), P(DEC), P(SUS), P(REL), P(ACURVE), P(CURVE));
        const float e2 = env_tick(&v->env2, dt, P(E2A), 0, P(E2D), P(E2S), P(E2R), P(ACURVE), P(CURVE));
        /* modulation sources */
        float src[9];
        src[0] = 0;
        src[1] = P(L1RETRIG) >= .5f ? lfo_tick(&v->lfo[0], r1 * ww_exp2(3.f * v->lrate[0]), (int)P(L1SHAPE), dt, P(L1FADE)) : e->glfo[0].out;
        src[2] = P(L2RETRIG) >= .5f ? lfo_tick(&v->lfo[1], r2 * ww_exp2(3.f * v->lrate[1]), (int)P(L2SHAPE), dt, P(L2FADE)) : e->glfo[1].out;
        src[3] = e2; src[4] = v->vel; src[5] = wheel; src[6] = press;
        src[7] = ((float)v->note - 60.f) / 48.f; src[8] = v->rnd;
        float d[12] = {0};
        for (int m = 0; m < WW_NMOD; m++) {
            const int s = (int)e->p[WW_P_M1S + m * 3], t = (int)e->p[WW_P_M1D + m * 3];
            if (s > 0 && t > 0) d[t] += src[s] * e->p[WW_P_M1A + m * 3];
        }
        /* LFO rate targets: +-3 octaves, used next block, on LFOs that restart per note (free LFOs are shared by all notes) */
        v->lrate[0] = ww_clampf(d[9], -1, 1); v->lrate[1] = ww_clampf(d[10], -1, 1);
        /* pitch and glide */
        if (v->pitch != v->pitch_to) {
            if (glide_ms <= 0) v->pitch = v->pitch_to;
            else {
                const float step = dt * 1000.f / glide_ms * 12.f;      /* an octave in GLIDE ms */
                if (v->pitch < v->pitch_to) { v->pitch += step; if (v->pitch > v->pitch_to) v->pitch = v->pitch_to; }
                else { v->pitch -= step; if (v->pitch < v->pitch_to) v->pitch = v->pitch_to; }
            }
        }
        const float pitch = v->pitch + base_shift + d[1] * 24.f;
        v->dive_ms += dt * 1000.f;
        const float dive = P(DIVE) != 0 ? P(DIVE) * ww_exp(-v->dive_ms / P(DIVET) * 3.f) : 0.f;
        const float warpf = ww_clampf(G(WAMT) + d[8], 0, 1);
        /* voices this block: what the knobs ask, capped by the note's budget; growth only while the budget has room */
        int na = (int)P(UNI), nb = P(BON) >= .5f ? (int)P(BUNI) : 0;
        if (na > v->capa) { const int c = osc_cost(na) - osc_cost(v->capa); if (c <= cpu_left) { cpu_left -= c; v->capa = na; } else na = v->capa; }
        if (nb > v->capb) { const int c = osc_cost(nb) - osc_cost(v->capb); if (c <= cpu_left) { cpu_left -= c; v->capb = nb; } else nb = v->capb; }
        voice_unison(e, v, na, nb, pitch + dive, ww_clampf(G(UDET) + d[7], 0, 1), G(UBLEND), G(USPREAD), ww_clampf(d[6], -1, 1), warpf, ww_clampf(G(BUDET) + d[7], 0, 1));
        /* amp at the block's end: envelope, velocity, matrix level; reached sample by sample */
        const float vs = P(VELSENS);
        float amp = ev * ((1 - vs) + vs * v->vel) * ww_clampf(1 + d[5], 0, 2);
        const float amp0 = v->amp, damp = (amp - amp0) / WW_BLOCK;
        /* filter */
        if (ftype) {
            const float oct = P(KTRK) * (pitch - 60.f) / 12.f + P(FENV) * e2 * 8.f + P(FVEL) * (v->vel - 1.f) * 3.f + d[3] * 6.f;
            ww_filter_set(&v->filt, ftype, G(CUT) * ww_exp2(oct), ww_clampf(G(RES) + d[4], 0, 1), G(FDRIVE), G(FSHAPE), e->sr);
        }
        /* the wave positions of A and B: from the last block's end to this one's, per sample */
        osc_layer_t LA, LB;
        layer_frames(&LA, v->pos, ww_clampf(G(POS) + d[2], 0, 1), v->level);
        v->pos = ww_clampf(G(POS) + d[2], 0, 1);
        if (nb > 0) layer_bframes(&LB, bw0, bw1, v->levelb);
        const int nu = v->nu, nt = v->nu + v->nb;
        /* the oscillators' level in the plugin's units: tables back to 1.0, osc level, the plugin's 0.5 */
        const float og = ww_wt_peak / 32768.f * G(LEVEL) * .5f;
        /* sub: a sine an octave down, centre */
        const float sub = ww_clampf(G(SUB) + d[11], 0, 1) * G(LEVEL) * .5f * .7071f;
        const uint32_t subinc = (uint32_t)(ww_clampf(ww_mtof(pitch - 12.f) / e->sr, 0, .49f) * 4294967296.0f);
        /* noise: white, a one-pole low cut, from mono to a different noise per ear */
        const float nzl = G(NOISE) * .35f, nzw = G(NOISEW);
        const float nzc = nzl > 0 ? ww_exp(-6.2831853f * G(NOISEHP) / e->sr) : 0;
        const osc_warp_t W = { warp, 1.f + 7.f * warpf, 1.f / (1.f + .6f * warpf), (uint32_t)((0.5f - 0.48f * warpf) * 4294967296.0f), .5f + .45f * warpf, og > ww_wt_peak / 32768.f * 5e-4f ? og : ww_wt_peak / 32768.f * 5e-4f };   /* never 0: the fold and clip divide by it */
        const int jp = (int)P(UMODE) == 2 && nu > 1;
        float jg = 0, jdn = 0;
        if (jp) {
            float fh = ww_mtof(pitch); if (fh > .45f * e->sr) fh = .45f * e->sr;
            const float x = 3.14159265f * fh / e->sr; jg = x + x * x * x / 3 + 2 * x * x * x * x * x / 15;
            jdn = 1.f / (1 + 1.41421356f * jg + jg * jg);
        }
        float a = amp0;
        const int fading = v->state == 2;
        for (int i = 0; i < WW_BLOCK; i++) {
            float sl = 0, sr = 0;
            for (int u = 0; u < nu; u++) { const float y = osc_sample(v, u, u < WW_HQ_VOICES, &LA, &W); sl += y * v->gl[u]; sr += y * v->gr[u]; }
            sl *= og; sr *= og;
            if (jp) {
                float *z = v->hp_z;
                float hp = (sl - (1.41421356f + jg) * z[0] - z[1]) * jdn, bp = jg * hp + z[0];
                z[0] = jg * hp + bp; z[1] += 2 * jg * bp; sl = hp;
                hp = (sr - (1.41421356f + jg) * z[2] - z[3]) * jdn; bp = jg * hp + z[2];
                z[2] = jg * hp + bp; z[3] += 2 * jg * bp; sr = hp;
            }
            if (nt > nu) {
                float bl = 0, br = 0;
                for (int u = nu; u < nt; u++) { const float y = osc_sample(v, u, u - nu < WW_HQ_VOICES, &LB, &W); bl += y * v->gl[u]; br += y * v->gr[u]; }
                sl += bl * og; sr += br * og;
                LB.w += LB.dw;
            }
            if (nzl > 0) {
                const float n0 = rnd_bi(&v->nseed), n1 = rnd_bi(&v->nseed);
                const float xl = n0, xr = n0 + (n1 - n0) * nzw;
                v->nz_y[0] = nzc * (v->nz_y[0] + xl - v->nz_x[0]); v->nz_x[0] = xl;
                v->nz_y[1] = nzc * (v->nz_y[1] + xr - v->nz_x[1]); v->nz_x[1] = xr;
                sl += v->nz_y[0] * nzl; sr += v->nz_y[1] * nzl;
            }
            if (sub > 0) {
                v->subph += subinc;
                const float s2 = sin_turn((float)v->subph * 2.3283064e-10f) * sub;
                sl += s2; sr += s2;
            }
            if (ftype) ww_filter_proc(&v->filt, &sl, &sr);
            a += damp;
            float gn = a;
            if (fading) { v->fade -= v->fade_step; if (v->fade < 0) v->fade = 0; gn *= v->fade; }
            L[i] += sl * gn;
            R[i] += sr * gn;
            LA.w += LA.dw;
        }
        v->amp = amp;
        if ((fading && v->fade <= 0) || (v->env.st == 0 && !fading && ev <= 0)) v->state = 0;
    }

    /* the FX chain and the output stage */
    ww_fx_process(e->fx, e, L, R);

    if (tdg != 0 || tg < 1) {
        for (int i = 0; i < WW_BLOCK; i++) {
            tg += tdg; if (tg < 0) tg = 0; if (tg > 1) tg = 1;
            L[i] *= tg; R[i] *= tg;
        }
        if (e->build_ready) for (int i = 0; i < WW_BLOCK; i++) L[i] = R[i] = 0;
    }
    e->tgain = tg;
}

void ww_render_f(ww_engine_t *e, float *outL, float *outR, int n)
{
    for (int s = 0; s < n; s += WW_BLOCK) render_block(e, outL + s, outR + s);
}

void ww_render(ww_engine_t *e, int32_t *outL, int32_t *outR, int n)
{
    for (int s = 0; s < n; s += WW_BLOCK) {
        render_block(e, e->bufL, e->bufR);
        for (int i = 0; i < WW_BLOCK; i++) {
            float l = e->bufL[i] * 32768.f, r = e->bufR[i] * 32768.f;
            l = l > 65535.f ? 65535.f : l < -65535.f ? -65535.f : l;
            r = r > 65535.f ? 65535.f : r < -65535.f ? -65535.f : r;
            outL[s + i] = (int32_t)l; outR[s + i] = (int32_t)r;
        }
    }
}
