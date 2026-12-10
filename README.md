# WhiskerWave FM1

WhiskerWave, the wavetable synth of the Studio 87 cat suite, as its own firmware for the M-VAVE FM-1.
One synth, made to sound like the plugin: smooth, clean, mix ready, with an arp and a mix-ready FX chain.

**Status: engine in development.** Nothing here runs on an FM-1 yet. Do not flash anything from this repo.

## What is here

- `engine/`: the synth engine in plain C (no malloc, no libm). It builds for the FM-1, for the host tests,
  and later for a test page in the browser.
- `tools/make_tables.py`: turns the plugin's 41 wavetables into the FM-1 format (28 of them, the ones the
  plugin's presets play, in 640 KiB of flash).
- `tests/host_test.c`: aliasing, clicks, levels, table changes. `tools/compare_plugin.py`: harmonic by
  harmonic against what the plugin plays.
- `docs/ENGINE.md`: how the engine works and what was measured.

## Build and test (Linux or macOS)

```
git clone https://github.com/SpeakingColors/Whiskerwave-vst ../whiskerwave-vst
pip install numpy
make test
make compare
```

GitHub Actions runs the same on every push.

## Plan

1. Engine on the computer, tested against the plugin, with a playable test page.
2. A test firmware on the unit: screen, a sine, and the safe update paths.
3. Keys, knobs, screen, MIDI and saving on the unit.
4. Arp.
5. FX: low cut and EQ, drive, chorus, delay, reverb, disperser, opto leveller, OTT, multiband compressor and
   limiter (Trance Master 2), output stage.
6. Presets made for the FM1 engine.
7. Screen layout and manual.
8. Release with an installer page.

## Credits

The sound, tables and maths come from the WhiskerWave plugin (SpeakingColors/Whiskerwave-vst). Other FM-1
firmwares (Felucca, SLOOP, Dinghy, fm1-dock, m-bootloader, M-VAVE's fm1_open) were studied to learn how the
FM-1 works; no code was copied from them.

Not affiliated with or endorsed by M-VAVE.

## Licence

AGPL-3.0, as the WhiskerWave plugin.
