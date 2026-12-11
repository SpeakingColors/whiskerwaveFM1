# WhiskerWave FM1 engine

Plain C99, no malloc, no libm. Control-rate work (pitch, unison, envelopes, table level) runs once every
32 samples in float; the table reads are integer (Q15 samples, 32-bit phases, every product inside 32 bits),
and the filter and FX run in float.
Sample rate: the FM-1's 44,117.6 Hz (24 MHz / 544).

## Wavetables

The plugin has 41 tables of 32 frames x 2048 samples (5.37 MB) and builds 11 band-limited levels per frame
when a table is used. The FM-1 has 1 MB of flash in all, so:

- **Flash** holds 28 tables (the ones the plugin's 102 factory presets play), each frame as its harmonics
  1..256 (int16 real and imaginary, 1 KB). Frames that are close to the crossfade of their neighbours are
  left out and rebuilt as that crossfade, which is what the plugin's morph does anyway. 640 frames are
  shared out worst table first: every one of the 32 frames of every table is within -43 dB of the plugin's
  (median -52 dB). 640 KiB.
- **RAM** holds the chosen table: 32 frames, 9 levels each, built from the harmonics by an inverse FFT
  (`engine/ww_build.c`, about 2 ms on a PC). 230 KB. A table change fades the sound out over 6 ms, builds,
  and fades back in.

Level l keeps harmonics up to 256 >> l and is read with 4-point Hermite interpolation. Its size gives 4
samples per cycle of the top harmonic at level 0, 8 at levels 1 and 2, 16 above. Measured on a band-limited
saw (energy off the harmonics against the harmonics):

| reading | note 36 (65 Hz) | note 48 | notes 60 to 108 |
| --- | --- | --- | --- |
| WhiskerWave FM1 | -57.5 dB | -65.5 dB | -64 to -65 dB |
| the plugin (2048-sample frames, linear) | about -54 dB | about -66 dB | lower |

Tried and dropped: frames stored as waveforms (4x the flash for the same frames), linear interpolation on
short levels (-42 dB), Hermite on 4x levels (-48 dB). A smaller RAM layout (level 0 at 512 samples) saves
33 KB and costs 10 dB of aliasing under 86 Hz; it is one line in `engine/ww_build.c` if the FX need the RAM.

## Against the plugin

`make compare` renders held notes (48, 72, 96) at positions 0, 0.37 and 1 of ten tables and compares every
harmonic louder than -50 dB with the plugin's own table read: level within 0.01 dB on average, harmonics
within 0.15 dB, worst 1.3 dB (Reese Base halfway through its morph, a table stored with few frames).

## Voice

- Unison up to 8 voices with the plugin's laws: Classic, Supersaw, JP Super (with its 2-pole high-pass at
  the note), Octaves, Power, Minor; detune, centre blend, stereo spread; random start phase.
- The plugin's digital ADSR with its attack and decay curves.
- 8 notes (the poly setting), 12 slots: stolen and repeated notes fade out over 6 ms on spare slots.
- A repeated note starts its envelope where the old one was. Knobs (position, level, detune, blend,
  spread) glide over 15 ms. Envelope and knob values move per sample.

Measured (tests/host_test.c): a stolen note bends the wave no more than the same note started from silence
(-29.6 against -30.0 dB); a repeated note -42.7 dB; a 1 ms release -42.7 dB; a table change's fade-out
-56.3 dB. A voice cut dead would be about 0 dB.

## Filter, modulation, warps, arp

- 15 filter models ported from the plugin: LP 12, LP 24, HP 12, HP 24, BP 12, Notch, Ladder 24, Acid 18,
  Dirty 12, Mono Ladder, Raw 12, Morph, Vowel, Phaser, DJ. Coefficients move per sample; drive is a 2x
  oversampled tanh. The comb filters were left out (their delay lines cost RAM the FX need).
- Envelope 2 (filter and matrix), two LFOs (7 shapes, tempo sync, free or per note, fade-in), a 6-slot
  matrix: sources LFO 1, LFO 2, Env 2, velocity, mod wheel, pressure, key, random; targets pitch, position,
  cutoff, resonance, level, pan, detune, warp, LFO 1 rate, LFO 2 rate, sub. The LFO rate targets act on
  LFOs set to restart per note.
- Warps: Bend, PWM, Sync (polyBLEP), Fold and Clip (first-order ADAA, fed a lower table level).
  Aliasing at amount 0.6, note 72, against the plugin's Normal quality with the same table
  (`tools/plugin_warp_alias.py`): Bend -34.3 (plugin -25.7), Sync -25.4 (-12.6), Fold -35.3 (-27.2),
  Clip -50.5 (-34.4) dB; PWM -71.8 dB (the plugin has none).
- Poly, mono and legato with a note stack, glide, bend range.
- Arp: 12 orders, 24 rhythms of our own, 1 to 4 octaves, gate, swing, latch, 13 divisions. Measured: a 1/16
  at 120 BPM steps every 125.0 ms.

## FX chain (in this order)

1. Low cut, low shelf, mid peak, high shelf.
2. Drive: tube, tape or hard, anti-aliased (ADAA), level matched, tone, mix.
3. Chorus: 1, 2 or 3 voices.
4. Delay: tempo synced (13 divisions), ping-pong, tone and a 150 Hz high-pass in the feedback, 0.75 s.
5. Reverb: 8-line feedback delay network, modulated, damped, pre-delay, low cut into it.
6. Disperser: 16 all-pass stages.
7. Opto compressor: 3:1, soft knee, two-stage release.
8. OTT: three bands, upward and downward, optional low band skip.
9. Multiband compressor and limiter, the Trance Master 2 values (crossovers 113, 1374, 8152 Hz; ratios,
   attacks, releases and band limiters as in the preset; mix 75 %). The threshold and make-up rule are ours.
10. Output: mono bass below a set frequency, width, DC blocker, master, loudness clipper (up to +6 dB into a
    soft clip at the ceiling, ADAA), 1.5 ms look-ahead limiter at the ceiling.

Measured: every FX on, 6 notes x 8 unison, master +12 dB: peak 0.889 against a ceiling of 0.891, no bad
samples, silent 12 s after the notes end. Delay 1/4 at 120 BPM: echo at 500 ms (plus the limiter's 1.5 ms).

## Oscillator B, noise, pitch dive

- Oscillator B: a second layer with its own table, octave, semi, fine, level, pan and up to 8 unison voices (own
  detune). The RAM holds one built table, so B plays one frame: the frame at B position, built (2.4 ms on the device)
  into one of two buffers and crossfaded over 10 ms when the table or position changes.
- Unison up to 16 voices on A. The first two voices of each layer read with Hermite; the side voices read linearly
  on the 8x and 16x oversampled levels (8 voices at one pitch: -59 to -70 dB aliasing, all-Hermite -71 to -74, the
  plugin's Normal quality -54 to -66).
- Noise: white, a one-pole low cut, mono to a different noise per ear. Pitch dive: the plugin's (start this far off,
  fall into tune with exp(-3 t / time)).

## On the FM-1's CPU

`bench/` builds the engine with JieLi's pi32v2 compiler and the FM-1 firmwares' FPU flags (`-mcpu=r3 -mfprev1
-ffp-contract=off`) and runs it in fm1-emu (joakimeriksson/fm1-emu); CI does it on every push. Instructions a sample
(the budget at 360 MHz is 8,160 cycles a sample; the emulator counts one cycle an instruction):

| scenario | before | now |
| --- | --- | --- |
| idle | 1,028 | 849 |
| 1 note, 16 unison | 2,913 | 2,305 |
| 8 notes x 8 unison | 8,925 | 5,693 |
| 8 notes x 8 unison, LP 24 | 11,406 | 5,742 |
| all FX, 1 note | 5,880 | 4,293 |
| 8 x (8 A + 4 B), Ladder, all FX | 20,540 | 6,275 (the budget at work) |

FX each, on one plain note (1,056 without): EQ 1,193, drive 1,336, chorus 1,325, delay 1,202, reverb 1,571,
disperser (0.4) 1,499, opto 1,095, OTT 1,455, multiband 1,641, clipper 1,279.

The engine keeps itself inside WW_CPU_BUDGET (6,000 a sample) with a cost model from these numbers: a new note gets
the unison the budget leaves, and if not even one voice fits the oldest note gives way. The device may need fewer
instructions per cycle than the emulator's model; the first build on the unit measures that.

A table change builds 32 frames x 9 levels: 77 ms on the device before the FFT's twiddles were computed once a stage
(the host went from 1.86 to 1.23 ms); the sound fades out for it and back in.

## Presets

59 factory presets: the WhiskerWave plugin's presets of the same names, ported (`tools/port_plugin_presets.py`):
translated into what the FM1 engine has, then tuned until they measure close to the plugin's own render (the plugin's
JS engine, which is parity tested against the plugin). The distance (`match` in presets/presets.json) adds the
long-term spectrum (1/3 octave, dB), the stereo width in three bands and the envelope. Most are 1 to 3; furthest:
Acid Bass 6.3, Growl Bass 5.8, Hardstyle Screech 5.3 (the plugin's Scream filter and its distortion before the filter
are approximated), Trance Gate Bass 4.8 (the plugin's pump is LFO 2 on the level here). Rawstyle Square Lead plays an
octave lower than the plugin's, as the user plays it.

`make levels` sets each MASTER so a phrase peaks at -2 dBFS (basses -5.5); `tools/preset_audit` checks every preset:
no bad samples, no DC, no clicks at note on or off, basses mono under 120 Hz, no harsh top. `make test` runs both.

## Size and speed

RAM: tables 244,460 B (A and B's two frames), FX 117,616 B (the delay at half the rate: 0.75 s in 66 KB), engine
23,968 B: 377 KiB of about 432 KiB. Flash: the benchmark image (code, tables, presets) is 725 KB; Felucca's app slot is
568 KiB, so WhiskerWave FM1 needs its own flash layout (or a 512 KiB table budget, every frame within about -40 dB).

## Known

A repeated note's restart measures -35.3 dB (a note from silence -29.7 dB). Worth a listen on the unit.
