/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Every WhiskerWave FM1 parameter in one list: id, short name, min, max, default, step (0 = smooth),
 * glide (1 = moves over WW_GLIDE_MS when set). The engine, presets, the screen and the test page all read it. */
#ifndef WW_PARAMS_H
#define WW_PARAMS_H

#define WW_PARAM_LIST(X) \
    /* oscillator */ \
    X(TABLE, "Table", 0, 27, 0, 1, 0) \
    X(POS, "Position", 0, 1, 0, 0, 1) \
    X(OCT, "Octave", -3, 3, 0, 1, 0) \
    X(SEMI, "Semi", -12, 12, 0, 1, 0) \
    X(FINE, "Fine", -100, 100, 0, 0, 0) \
    X(LEVEL, "Osc level", 0, 1, 0.75f, 0, 1) \
    X(RND, "Phase random", 0, 1, 1, 0, 0) \
    X(WARP, "Warp", 0, 5, 0, 1, 0) \
    X(WAMT, "Warp amount", 0, 1, 0, 0, 1) \
    X(SUB, "Sub level", 0, 1, 0, 0, 1) \
    X(UNI, "Unison", 1, 16, 1, 1, 0) \
    X(UDET, "Detune", 0, 1, 0.25f, 0, 1) \
    X(UMODE, "Unison mode", 0, 5, 0, 1, 0) \
    X(UBLEND, "Blend", 0, 1, 0.5f, 0, 1) \
    X(USPREAD, "Spread", 0, 1, 0.7f, 0, 1) \
    /* oscillator B: a second layer on the same table */ \
    X(BON, "Osc B", 0, 1, 0, 1, 0) \
    X(BTABLE, "B table", 0, 27, 0, 1, 0) \
    X(BPOS, "B position", 0, 1, 0, 0, 0) \
    X(BOCT, "B octave", -3, 3, 0, 1, 0) \
    X(BSEMI, "B semi", -24, 24, 0, 1, 0) \
    X(BFINE, "B fine", -100, 100, 0, 0, 0) \
    X(BLEVEL, "B level", 0, 1, 0.5f, 0, 1) \
    X(BUNI, "B unison", 1, 8, 1, 1, 0) \
    X(BUDET, "B detune", 0, 1, 0.25f, 0, 1) \
    X(BPAN, "B pan", -1, 1, 0, 0, 1) \
    /* noise and pitch dive */ \
    X(NOISE, "Noise", 0, 1, 0, 0, 1) \
    X(NOISEHP, "Noise low cut", 20, 16000, 2000, 0, 1) \
    X(NOISEW, "Noise width", 0, 1, 1, 0, 1) \
    X(DIVE, "Pitch dive", -24, 24, 0, 0, 0) \
    X(DIVET, "Dive time", 5, 2000, 120, 0, 0) \
    /* filter */ \
    X(FTYPE, "Filter", 0, 15, 0, 1, 0) \
    X(CUT, "Cutoff", 20, 20000, 20000, 0, 1) \
    X(RES, "Resonance", 0, 1, 0, 0, 1) \
    X(FDRIVE, "Filter drive", 0, 1, 0, 0, 1) \
    X(FSHAPE, "Shape", 0, 1, 0.5f, 0, 1) \
    X(KTRK, "Key track", 0, 1, 0, 0, 0) \
    X(FENV, "Env amount", -1, 1, 0, 0, 1) \
    X(FVEL, "Vel > cutoff", 0, 1, 0, 0, 0) \
    /* amp envelope */ \
    X(ATK, "Attack", 0.5f, 10000, 2, 0, 0) \
    X(HOLD, "Hold", 0, 2000, 0, 0, 0) \
    X(DEC, "Decay", 1, 10000, 400, 0, 0) \
    X(SUS, "Sustain", 0, 1, 0.7f, 0, 0) \
    X(REL, "Release", 1, 15000, 180, 0, 0) \
    X(ACURVE, "Attack curve", -1, 1, 0, 0, 0) \
    X(CURVE, "Decay curve", -1, 1, -0.4f, 0, 0) \
    X(VELSENS, "Velocity", 0, 1, 0, 0, 0) \
    /* envelope 2 (filter and matrix) */ \
    X(E2A, "Env2 attack", 0.5f, 10000, 1, 0, 0) \
    X(E2D, "Env2 decay", 1, 10000, 300, 0, 0) \
    X(E2S, "Env2 sustain", 0, 1, 0, 0, 0) \
    X(E2R, "Env2 release", 1, 15000, 200, 0, 0) \
    /* LFOs: shape 0 sine 1 triangle 2 saw up 3 saw down 4 square 5 S&H 6 smooth random; sync 0 = free (Hz) */ \
    X(L1SHAPE, "LFO1 shape", 0, 6, 0, 1, 0) \
    X(L1RATE, "LFO1 rate", 0.02f, 30, 5, 0, 0) \
    X(L1SYNC, "LFO1 sync", 0, 12, 0, 1, 0) \
    X(L1RETRIG, "LFO1 retrig", 0, 1, 0, 1, 0) \
    X(L1FADE, "LFO1 fade", 0, 5000, 0, 0, 0) \
    X(L2SHAPE, "LFO2 shape", 0, 6, 1, 1, 0) \
    X(L2RATE, "LFO2 rate", 0.02f, 30, 0.5f, 0, 0) \
    X(L2SYNC, "LFO2 sync", 0, 12, 0, 1, 0) \
    X(L2RETRIG, "LFO2 retrig", 0, 1, 1, 1, 0) \
    X(L2FADE, "LFO2 fade", 0, 5000, 0, 0, 0) \
    /* matrix: source 0 off 1 LFO1 2 LFO2 3 Env2 4 velocity 5 mod wheel 6 pressure 7 key 8 random; */ \
    /* destination 0 off 1 pitch 2 position 3 cutoff 4 resonance 5 level 6 pan 7 detune 8 warp 9 LFO1 rate 10 LFO2 rate 11 sub */ \
    X(M1S, "Mod1 source", 0, 8, 5, 1, 0) X(M1D, "Mod1 target", 0, 11, 1, 1, 0) X(M1A, "Mod1 amount", -1, 1, 0, 0, 0) \
    X(M2S, "Mod2 source", 0, 8, 0, 1, 0) X(M2D, "Mod2 target", 0, 11, 0, 1, 0) X(M2A, "Mod2 amount", -1, 1, 0, 0, 0) \
    X(M3S, "Mod3 source", 0, 8, 0, 1, 0) X(M3D, "Mod3 target", 0, 11, 0, 1, 0) X(M3A, "Mod3 amount", -1, 1, 0, 0, 0) \
    X(M4S, "Mod4 source", 0, 8, 0, 1, 0) X(M4D, "Mod4 target", 0, 11, 0, 1, 0) X(M4A, "Mod4 amount", -1, 1, 0, 0, 0) \
    X(M5S, "Mod5 source", 0, 8, 0, 1, 0) X(M5D, "Mod5 target", 0, 11, 0, 1, 0) X(M5A, "Mod5 amount", -1, 1, 0, 0, 0) \
    X(M6S, "Mod6 source", 0, 8, 0, 1, 0) X(M6D, "Mod6 target", 0, 11, 0, 1, 0) X(M6A, "Mod6 amount", -1, 1, 0, 0, 0) \
    /* voice */ \
    X(POLY, "Voices", 1, 8, 8, 1, 0) \
    X(VMODE, "Mode", 0, 2, 0, 1, 0) /* 0 poly 1 mono 2 legato */ \
    X(GLIDE, "Glide", 0, 2000, 0, 0, 0) \
    X(BENDR, "Bend range", 0, 24, 2, 1, 0) \
    /* arp: order 0 up 1 down 2 up-down 3 down-up 4 played 5 random 6 chord 7 up 2 8 converge 9 diverge 10 pinky 11 thumb */ \
    X(ARP, "Arp", 0, 1, 0, 1, 0) \
    X(ARPORD, "Arp order", 0, 11, 0, 1, 0) \
    X(ARPDIV, "Arp rate", 0, 12, 2, 1, 0) \
    X(ARPOCT, "Arp octaves", 1, 4, 1, 1, 0) \
    X(ARPGATE, "Arp gate", 0.05f, 1, 0.6f, 0, 0) \
    X(ARPSWING, "Arp swing", 0, 0.75f, 0, 0, 0) \
    X(ARPLATCH, "Arp latch", 0, 1, 0, 1, 0) \
    X(ARPRHY, "Arp rhythm", 0, 23, 0, 1, 0) \
    /* FX 1 low cut and EQ */ \
    X(LOWCUT, "Low cut", 10, 500, 20, 0, 1) \
    X(EQLO, "Low", -12, 12, 0, 0, 1) \
    X(EQMF, "Mid freq", 200, 8000, 1500, 0, 1) \
    X(EQMID, "Mid", -12, 12, 0, 0, 1) \
    X(EQHI, "High", -12, 12, 0, 0, 1) \
    /* FX 2 drive: type 0 tube 1 tape 2 hard */ \
    X(DRV, "Drive", 0, 1, 0, 0, 1) \
    X(DRVTYPE, "Drive type", 0, 2, 0, 1, 0) \
    X(DRVTONE, "Drive tone", 0, 1, 0.5f, 0, 1) \
    X(DRVMIX, "Drive mix", 0, 1, 1, 0, 1) \
    /* FX 3 chorus: mode 0 classic 1 wide 2 ensemble */ \
    X(CHMIX, "Chorus", 0, 1, 0, 0, 1) \
    X(CHRATE, "Chorus rate", 0.05f, 5, 0.6f, 0, 0) \
    X(CHDEPTH, "Chorus depth", 0, 1, 0.5f, 0, 1) \
    X(CHMODE, "Chorus mode", 0, 2, 0, 1, 0) \
    /* FX 4 delay: time as a division of the beat (see ww_div_beats) */ \
    X(DLMIX, "Delay", 0, 1, 0, 0, 1) \
    X(DLDIV, "Delay time", 0, 12, 7, 1, 0) \
    X(DLFB, "Feedback", 0, 0.95f, 0.35f, 0, 1) \
    X(DLTONE, "Delay tone", 0, 1, 0.6f, 0, 1) \
    X(DLPING, "Ping-pong", 0, 1, 1, 1, 0) \
    /* FX 5 reverb */ \
    X(RVMIX, "Reverb", 0, 1, 0, 0, 1) \
    X(RVSIZE, "Size", 0, 1, 0.6f, 0, 1) \
    X(RVDAMP, "Damping", 0, 1, 0.5f, 0, 1) \
    X(RVPRE, "Pre-delay", 0, 100, 10, 0, 0) \
    X(RVLOCUT, "Reverb low cut", 20, 1000, 200, 0, 1) \
    /* FX 6 disperser */ \
    X(DSAMT, "Disperser", 0, 1, 0, 0, 1) \
    X(DSFREQ, "Disp freq", 40, 4000, 300, 0, 1) \
    X(DSPINCH, "Pinch", 0, 1, 0.5f, 0, 1) \
    /* FX 7 opto leveller (LA-2A style, 0..100 like the hardware) */ \
    X(OPTO, "Opto", 0, 1, 0, 1, 0) \
    X(OPPEAK, "Peak reduction", 0, 100, 22, 0, 1) \
    X(OPGAIN, "Opto gain", 0, 100, 50, 0, 1) \
    X(OPMIX, "Opto mix", 0, 1, 1, 0, 1) \
    /* FX 8 OTT squeeze */ \
    X(OTT, "OTT depth", 0, 1, 0, 0, 1) \
    X(OTTUP, "OTT upward", 0, 1, 1, 0, 1) \
    X(OTTDN, "OTT downward", 0, 1, 1, 0, 1) \
    X(OTTLOW, "OTT low band", 0, 1, 1, 1, 0) \
    /* FX 9 multiband compressor and limiter (Trance Master 2 inside) */ \
    X(MB, "Multiband", 0, 1, 0, 1, 0) \
    X(MBMIX, "MB mix", 0, 1, 0.75f, 0, 1) \
    X(MBIN, "MB input", -12, 12, 0, 0, 1) \
    X(MBLOW, "MB low band", 0, 1, 0, 1, 0) \
    /* FX 10 output: mono bass below MONOB (0 = off), soft clipper, limiter ceiling */ \
    X(MONOB, "Mono bass", 0, 300, 0, 0, 0) \
    X(WIDTH, "Width", 0, 2, 1, 0, 1) \
    X(CLIP, "Clipper", 0, 1, 0, 0, 1) \
    X(CEIL, "Ceiling", -12, 0, -1, 0, 0) \
    X(MASTER, "Master", -60, 12, -6, 0, 1) \
    X(TEMPO, "Tempo", 40, 250, 128, 0, 0)

enum {
#define WW_X(id, name, lo, hi, def, step, glide) WW_P_##id,
    WW_PARAM_LIST(WW_X)
#undef WW_X
    WW_NPARAMS
};

typedef struct { const char *key, *name; float lo, hi, def, step; int glide; } ww_param_info_t;
extern const ww_param_info_t ww_param_info[WW_NPARAMS];

/* tempo divisions for LFO sync, the delay and the arp: beats (a quarter note = 1) */
#define WW_NDIV 13
extern const float ww_div_beats[WW_NDIV];
extern const char *const ww_div_names[WW_NDIV];

#endif
