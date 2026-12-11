// Renders one WhiskerWave plugin factory preset with the plugin's own JS engine (parity tested against the C++ plugin)
// to raw float32 stereo interleaved, for tools/match_presets.py.
// usage: node render_plugin_preset.js ww-dsp.js presets.json "<name>" <pattern> <out.f32> ['{"param": value}']
// pattern: chord (45 57 64 69 held 2 s), lead (one note 69 held 2 s), bass (36 held 1.5 s, 43 0.5 s), arp (57 60 64 held 3 s), fx (60 held 3 s)
const fs = require('fs');
{ let st = 0x9E3779B97F4A7C15n; const M = (1n << 64n) - 1n; Math.random = () => { st ^= (st << 13n) & M; st ^= st >> 7n; st ^= (st << 17n) & M; return Number(st >> 11n) / 9007199254740992; }; }
const G = {}; new Function('G', fs.readFileSync(process.argv[2], 'utf8') + ';WWMAKE(G);')(G);
const all = JSON.parse(fs.readFileSync(process.argv[3], 'utf8'));
const P = all.find(p => p.name === process.argv[4]); if (!P) { console.error('no preset ' + process.argv[4]); process.exit(1); }
const pat = process.argv[5], out = process.argv[6], SR = 44100;
if (process.argv[7]) Object.assign(P.p, JSON.parse(process.argv[7]));   // overrides (the user's own fixes)
const e = new G.Engine(SR); const pv = {}; for (const k in G.PR) pv[k] = G.PR[k].d; Object.assign(pv, P.p);
for (const k in pv) e.setParam(k, pv[k]);
'abcdef'.split('').forEach((o, i) => e.setTable(i, P.tabs[o], pv[o + '.sw'], pv[o + '.sk']));
e.msg({ t: 'chains', c: JSON.parse(JSON.stringify(P.chains)) }); e.msg({ t: 'slots', s: P.slots });
const ev = { chord: [[0, [45, 57, 64, 69], 2]], lead: [[0, [69], 2]], bass: [[0, [36], 1.5], [1.5, [43], .5]], arp: [[0, [57, 60, 64], 3]], fx: [[0, [60], 3]] }[pat];
const total = Math.max(...ev.map(x => x[0] + x[2])) + 1.5;
const B = 128, N = Math.ceil(total * SR / B), bl = new Float32Array(B), br = new Float32Array(B), o = new Float32Array(N * B * 2);
for (let b = 0; b < N; b++) {
  const t0 = b * B / SR, t1 = (b + 1) * B / SR;
  for (const [s, notes, d] of ev) { if (s >= t0 && s < t1) for (const n of notes) e.msg({ t: 'on', n, v: .85 }); if (s + d >= t0 && s + d < t1) for (const n of notes) e.msg({ t: 'off', n }); }
  e.process(bl, br, B); for (let i = 0; i < B; i++) { o[2 * (b * B + i)] = bl[i]; o[2 * (b * B + i) + 1] = br[i]; }
}
fs.writeFileSync(out, Buffer.from(o.buffer));
