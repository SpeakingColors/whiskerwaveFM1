# WhiskerWave FM1

WhiskerWave, the wavetable synth of the Studio 87 cat suite, as its own firmware for the M-VAVE FM-1.
One synth, made to sound like the plugin: smooth, clean, mix ready, with an arp and a mix-ready FX chain.

![WhiskerWave FM1 on the FM-1 (the mockup)](docs/screenshot.png)

**Status: engine and presets complete, measured on the FM-1's CPU in an emulator, with an interactive mockup of the
unit.** Nothing here runs on an FM-1 yet. Do not flash anything from this repo.

## What is here

- `engine/`: the synth engine in plain C (no malloc, no libm): wavetable oscillator with unison, sub and warps,
  15 filter models, two envelopes, two LFOs, a 6-slot matrix, mono/legato/glide, arp, and the FX chain.
- `presets/presets.json`: 59 factory presets, the plugin's presets ported and tuned against its render, level matched.
- `docs/UI.md`: the FM-1's controls and every screen page (the mockup is the firmware).
- `bench/`: the engine on the FM-1's CPU (JieLi's compiler, fm1-emu): instructions a sample.
- `web/`: the FM-1 mockup and a plain test page, both running the same engine compiled to WebAssembly (`make web`).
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
make web      # needs clang with the wasm32 target
```

GitHub Actions runs the same on every push.

## Plan

1. Done: engine on the computer, tested against the plugin; arp; FX chain (low cut and EQ, drive, chorus, delay,
   reverb, disperser, opto, OTT, multiband compressor and limiter with the Trance Master 2 settings, output
   stage); 34 presets; playable web test page.
2. Next: a test firmware on the unit: screen, a sine, and the safe update paths.
3. Keys, knobs, screen, MIDI and saving on the unit.
4. Screen layout and manual.
5. Release with an installer page.

## Credits

The sound, tables and maths come from the WhiskerWave plugin (SpeakingColors/Whiskerwave-vst). Other FM-1
firmwares (Felucca, SLOOP, Dinghy, fm1-dock, m-bootloader, M-VAVE's fm1_open) were studied to learn how the
FM-1 works; no code was copied from them.

Not affiliated with or endorsed by M-VAVE.

## Licence

AGPL-3.0, as the WhiskerWave plugin.
