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

## Presets

34 factory presets (`presets/presets.json`): leads, plucks, basses, keys, pads, arps and FX, built from the
Studio 87 recipe libraries and the plugin's favourites rebuilt for one oscillator. `make levels` sets each
MASTER so a typical phrase peaks at -2 dBFS (basses -5.5 dBFS); `make test` checks it.

## Size and speed

RAM: built table 230,080 B, FX 182,772 B, engine 16,824 B: 420 KiB. Felucca shows about 432 KiB usable, so
the device layer has about 12 KiB; if it needs more, the delay drops to 0.5 s (22 KB) or the table level 0
to 512 samples (33 KB). Host speed with everything on (8 notes x 8 unison, filter, all FX): 8.4 % of real
time on a PC. The device numbers (CPU per voice, free RAM) come from the first build on the unit.

## Known

A repeated note's restart now measures -35.3 dB (it was -42.7 dB before the filter and amp changes), still
well under a note started from silence (-29.7 dB). Worth a look on the unit.
