# WhiskerWave FM1 engine

Plain C99, no malloc, no libm. Control-rate work (pitch, unison, envelopes, table level) runs once every
32 samples in float; the audio loop is integer (Q15 samples, 32-bit phases, every product inside 32 bits).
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

## Not yet

Filter, LFOs and mod matrix, warps, the arp, the FX chain, presets. The device numbers (CPU per voice,
free RAM) come from the first build on the unit.
