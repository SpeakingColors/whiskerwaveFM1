# WhiskerWave FM1 on the FM-1: controls and screen

The approved mockup is the firmware: `web/fm1_mockup.template.html` (built by `make web` into
`build/web/fm1-mockup.html`, the same engine compiled to WebAssembly). The firmware's screen and controls follow it.

![The mockup](screenshot.png)

## Controls

| Control | What it does |
| --- | --- |
| MASTER | Output level (a pot with end stops) |
| SELECT | Tempo for the arp, synced LFOs and the delay (MIDI clock overrides it) |
| PRESETS | Steps through the presets; the screen shows the name |
| ALGORITHM | Oscillator A's wavetable (28 tables) |
| KNOB 1 to 4 | The four columns of the page on the screen |
| EDIT | Oscillator A, warp, unison, noise, pitch dive, filter (press again: next page) |
| SCL | Oscillator B (press again: next page) |
| ENV | Amp envelope, envelope 2 |
| LFO | LFO 1 and 2, the six modulation slots |
| FX | EQ, drive, chorus, delay, reverb, disperser, opto, OTT, multiband |
| GLO | Voices, glide, bend range; output stage |
| HOME | The preset, its tables, the output meter (dB) |
| SAVE | Keeps the sound in a user slot |
| ARP | Arp on or off; held: the arp pages |
| SEQ | Not used yet |
| PLAY | Arp hold (latch) |
| REC | All notes off |
| OCT- / OCT+ | Keys an octave down / up; both: back to the middle |
| Keys | F3 to G5 (27 touch keys), velocity from where the key is touched |

## Screen (240 x 240)

Every page: a header (page name, page dots, tempo, ARP), a picture of what the page changes (wave, warped wave, unison
spread, filter curve in dB, envelope with the playing note's level, LFO with its value, the modulation slots, EQ curve
in dB, drive curve, chorus voices, delay taps, reverb decay in dB, disperser group delay, gain reduction meters in dB,
voices, output meters in dB with the ceiling and the limiter), and four cards for KNOB 1 to 4.

| Button | Page | Title | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- | --- | --- |
| EDIT | 1 | OSC A | Table | Position | Octave | Semi |
| EDIT | 2 | OSC A | Osc level | Fine | Phase random | Sub level |
| EDIT | 3 | WARP | Warp | Warp amount | Noise | Noise low cut |
| EDIT | 4 | UNISON | Unison | Detune | Unison mode | Blend |
| EDIT | 5 | UNISON | Spread | Noise width | Pitch dive | Dive time |
| EDIT | 6 | FILTER | Filter | Cutoff | Resonance | Filter drive |
| EDIT | 7 | FILTER | Shape | Key track | Env amount | Vel > cutoff |
| SCL | 1 | OSC B | Osc B | B table | B position | B octave |
| SCL | 2 | OSC B | B semi | B fine | B level | B pan |
| SCL | 3 | OSC B | B unison | B detune | - | - |
| ENV | 1 | AMP ENV | Attack | Hold | Decay | Sustain |
| ENV | 2 | AMP ENV | Release | Attack curve | Decay curve | Velocity |
| ENV | 3 | ENV 2 | Env2 attack | Env2 decay | Env2 sustain | Env2 release |
| LFO | 1 | LFO 1 | LFO1 shape | LFO1 rate | LFO1 sync | LFO1 retrig |
| LFO | 2 | LFO 2 | LFO2 shape | LFO2 rate | LFO2 sync | LFO2 retrig |
| LFO | 3 | LFO FADE | LFO1 fade | LFO2 fade | - | - |
| LFO | 4 | MOD 1 | Mod1 source | Mod1 target | Mod1 amount | - |
| LFO | 5 | MOD 2 | Mod2 source | Mod2 target | Mod2 amount | - |
| LFO | 6 | MOD 3 | Mod3 source | Mod3 target | Mod3 amount | - |
| LFO | 7 | MOD 4 | Mod4 source | Mod4 target | Mod4 amount | - |
| LFO | 8 | MOD 5 | Mod5 source | Mod5 target | Mod5 amount | - |
| LFO | 9 | MOD 6 | Mod6 source | Mod6 target | Mod6 amount | - |
| FX | 1 | EQ | Low cut | Low | Mid | High |
| FX | 2 | EQ / DRIVE | Mid freq | Drive | Drive type | Drive tone |
| FX | 3 | DRIVE / CHORUS | Drive mix | Chorus | Chorus rate | Chorus depth |
| FX | 4 | CHORUS / DELAY | Chorus mode | Delay | Delay time | Feedback |
| FX | 5 | DELAY / REVERB | Delay tone | Ping-pong | Reverb | Size |
| FX | 6 | REVERB | Damping | Pre-delay | Reverb low cut | - |
| FX | 7 | DISPERSER | Disperser | Disp freq | Pinch | - |
| FX | 8 | OPTO | Opto | Peak reduction | Opto gain | Opto mix |
| FX | 9 | OTT | OTT depth | OTT upward | OTT downward | OTT low band |
| FX | 10 | MULTIBAND | Multiband | MB mix | MB input | MB low band |
| GLO | 1 | VOICE | Voices | Mode | Glide | Bend range |
| GLO | 2 | OUTPUT | Mono bass | Width | Clipper | Ceiling |
| ARP | 1 | ARP | Arp order | Arp rate | Arp octaves | Arp gate |
| ARP | 2 | ARP | Arp swing | Arp latch | Arp rhythm | Arp |
