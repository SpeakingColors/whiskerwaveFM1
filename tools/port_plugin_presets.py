#!/usr/bin/env python3
"""Ports WhiskerWave plugin factory presets to WhiskerWave FM1: translates what the FM1 engine has, then tunes the result
against a render of the plugin preset (tools/match_presets.py) until it measures close. Writes presets/presets.json.

usage: port_plugin_presets.py [--jobs N] [names...]     (env: PLUGIN, WWJS as for match_presets.py)"""
import json, math, os, sys, multiprocessing as mp
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import match_presets as M

# the bank: plugin preset name, FM1 category (sets the test notes and the level target), and fixes the user asked for
BANK = [
    ("Init", "Lead"),
    # leads
    ("Hands Up Hyper Saw", "Lead"), ("Trance Mainliner", "Lead"), ("Euphoria Lead", "Lead"), ("Euphoric Lead", "Lead"),
    ("Uplifting Lead", "Lead"), ("JP Super Lead", "Lead"), ("Mix Ready Supersaw", "Lead"), ("Detune Super Lead", "Lead"),
    ("Anthem Stack", "Lead"), ("Hands Up Bright", "Lead"), ("Happy Hardcore Lead", "Lead"), ("Eurodance Saw", "Lead"),
    ("Synthwave Lead", "Lead"), ("Soft Mono Lead", "Lead"), ("Hoover Rave", "Lead"), ("Rawstyle Screamer", "Lead"),
    ("Rawstyle Square Lead", "Lead"), ("Hardstyle Screech", "Lead"), ("Screech Lead", "Lead"), ("Pluck to Lead", "Lead"),
    ("Simple Wonder", "Lead"),
    # plucks
    ("Dream Pluck", "Pluck"), ("Glass Pluck", "Pluck"), ("Bell Pluck", "Pluck"), ("JP Super Pluck", "Pluck"), ("Hoover Stab", "Pluck"),
    # basses
    ("Reese Bass", "Bass"), ("Neuro Reese", "Bass"), ("Sub Sine", "Bass"), ("Liquid Sub", "Bass"), ("Growl Bass", "Bass"),
    ("Acid Squelch", "Bass"), ("Acid Bass", "Bass"), ("Wobble Bass", "Bass"), ("Hardstyle Rumble", "Bass"), ("Trance Gate Bass", "Bass"),
    # keys
    ("FM Electric Piano", "Keys"), ("Glass Bell", "Keys"), ("Drawbar Organ", "Keys"),
    # pads
    ("Warm Pad", "Pad"), ("Choir Pad", "Pad"), ("Vowel Choir Pad", "Pad"), ("Strings Ensemble", "Pad"), ("Brass Swell", "Pad"),
    ("Glass Pad", "Pad"), ("Wide Odd Pad", "Pad"), ("Dark Drone", "Pad"), ("Trance Gate Pad", "Pad"),
    # arps
    ("Trance Arp", "Arp"), ("Rave Arp", "Arp"), ("Pulse Sweep Arp", "Arp"), ("Sequence Bass Arp", "Arp"), ("Digital Steps", "Arp"),
    # FX
    ("Laser Riser", "FX"), ("Noise Riser", "FX"), ("Alien Sweep", "FX"), ("Impact Boom", "FX"), ("Metal Hit", "FX"),
]
FIX = {"Rawstyle Square Lead": {"OCT_ALL": -1, "plugin": {"a.semi": -12, "b.semi": -12}}}   # the user: an octave too high; he plays it with Semi -12 on both

PLUG_FILT = {0: 'Off', 1: 'LP 12', 2: 'LP 12', 3: 'LP 24', 4: 'LP 24', 5: 'HP 12', 6: 'HP 12', 7: 'HP 24', 8: 'BP 12', 9: 'BP 12',
             10: 'Notch', 11: 'BP 12', 14: 'Ladder 24', 15: 'Ladder 24', 16: 'Acid 18', 17: 'HP 24', 18: 'BP 12', 19: 'Dirty 12',
             20: 'Morph', 21: 'LP 24', 22: 'Ladder 24', 23: 'Phaser', 24: 'Phaser', 25: 'Phaser', 29: 'Vowel', 30: 'Vowel', 31: 'Vowel',
             33: 'Phaser', 34: 'Phaser', 35: 'Phaser', 37: 'Vowel', 41: 'DJ', 44: 'Dirty 12', 45: 'BP 12', 47: 'Mono Ladder',
             48: 'Raw 12', 49: 'LP 24', 50: 'LP 24', 51: 'LP 12', 52: 'LP 24', 53: 'LP 24', 54: 'Morph', 55: 'Vowel'}
PLUG_WARP = {1: 3, 2: 1, 3: 1, 4: 1, 5: 2, 9: 4, 10: 5, 14: 4, 13: 5, 17: 5}
PSYNC = ['Hz', '1/1', '1/2', '1/4', '1/8', '1/16', '1/32', '1/4T', '1/8T', '1/16T', '1/4.', '1/8.', '1/16.']
OURDIV = ["1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2", "1 bar", "2 bars"]
def div_of(i):
    n = PSYNC[int(i)] if 0 <= int(i) < len(PSYNC) else '1/8.'
    n = {'1/1': '1 bar', '1/4.': '1/4D', '1/8.': '1/8D', '1/16.': '1/16D'}.get(n, n)
    return OURDIV.index(n) if n in OURDIV else 7
SRC = {'l1': 1, 'l2': 2, 'e2': 3, 'vel': 4, 'wheel': 5, 'at': 6, 'key': 7, 'rnd': 8}
DST = {'a.pos': (2, 1), 'f1.cut': (3, 5 / 6), 'f1.res': (4, 1), 'a.lvl': (5, 1), 'a.pan': (6, 1), 'a.ud': (7, 1), 'a.w1a': (8, 1), 's.sl': (11, 1)}

def ch_all(pp): return [v for v in pp['chains'].values() if v]

def translate(pp, defaults):
    P = dict(defaults); P.update(pp['p'])
    g = lambda k, d=0: P.get(k, d)
    tabs = pp['tabs']
    on = [o for o in 'abcdef' if g(o + '.on', 1 if o == 'a' else 0) and g(o + '.eng', 0) == 0]
    # the two loudest layers become A and B
    on.sort(key=lambda o: -g(o + '.lvl', .75))
    out = {}
    if on:
        a = on[0]
        out.update(TABLE=tabs[a], POS=round(g(a + '.pos'), 3), OCT=int(g(a + '.oct')), SEMI=int(max(-12, min(12, g(a + '.semi')))),
                   FINE=g(a + '.fine'), LEVEL=g(a + '.lvl', .75), RND=g(a + '.rnd', 1), UNI=int(min(16, g(a + '.uv', 1))),
                   UDET=g(a + '.ud', .25), UMODE=int(g(a + '.us')), UBLEND=g(a + '.ub', .5), USPREAD=g(a + '.usp', .7))
        w = int(g(a + '.w1'))
        if w in PLUG_WARP and g(a + '.w1a') > 0: out.update(WARP=PLUG_WARP[w], WAMT=g(a + '.w1a'))
        if g(a + '.dv'): out.update(DIVE=g(a + '.dv'), DIVET=g(a + '.dt', 120))
        # a layer at its own pitch: semi offset relative to A
        if len(on) > 1:
            b = on[1]
            rel = (g(b + '.oct') - g(a + '.oct')) * 12 + g(b + '.semi') - g(a + '.semi')
            out.update(BON=1, BTABLE=tabs[b], BPOS=round(g(b + '.pos'), 3), BOCT=int(max(-3, min(3, round(rel / 12)))),
                       BSEMI=int(max(-24, min(24, rel - 12 * round(rel / 12)))), BFINE=g(b + '.fine'), BLEVEL=g(b + '.lvl', .75),
                       BUNI=int(min(8, g(b + '.uv', 1))), BUDET=g(b + '.ud', .25), BPAN=g(b + '.pan'))
            if not out.get('DIVE') and g(b + '.dv'): out.update(DIVE=g(b + '.dv'), DIVET=g(b + '.dt', 120))
        # a third layer an octave down: the sub, if it is a plain octave under A
        if len(on) > 2:
            c = on[2]; rel = (g(c + '.oct') - g(a + '.oct')) * 12 + g(c + '.semi') - g(a + '.semi')
            if rel == -12: out['SUB'] = round(min(1, g(c + '.lvl', .75) * .6), 3)
    if g('s.sub'): out['SUB'] = round(min(1, out.get('SUB', 0) + g('s.sl', .5)), 3)
    if g('s.nz'): out.update(NOISE=round(min(1, g('s.nl', .3) * 1.2), 3), NOISEHP=max(20, g('s.nhp', 20)), NOISEW=g('s.nw', 0))
    # filter 1
    ft = PLUG_FILT.get(int(g('f1.type', 14)), 'LP 24')
    if ft != 'Off' and g('f1.cut', 9000) < 19000 or ft in ('Vowel', 'Phaser', 'BP 12', 'HP 12', 'HP 24', 'Notch', 'Morph'):
        out.update(FTYPE=ft, CUT=g('f1.cut', 9000), RES=g('f1.res', .2), FDRIVE=g('f1.drv'), KTRK=max(0, g('f1.kt', .25)))
        es = int(g('f1.es', 2))
        if g('f1.env') and es in (1, 2):
            out['FENV'] = round(g('f1.env') * 5 / 8, 3)
    # envelopes
    out.update(ATK=max(.5, g('e1.a', 2)), HOLD=g('e1.h'), DEC=max(1, g('e1.d', 400)), SUS=g('e1.s', .7), REL=max(1, g('e1.r', 180)), CURVE=g('e1.c', -.4))
    e2 = 'e2' if int(g('f1.es', 2)) == 2 else 'e1'
    # the amp envelope as a modulation source: Env 2 takes its shape when the filter does not need Env 2's own
    e1_src = any(sl['s'] == 'e1' for sl in pp['slots']) and (not g('f1.env') or int(g('f1.es', 2)) == 1)
    if e1_src: e2 = 'e1'
    out.update(E2A=max(.5, g(e2 + '.a', 2)), E2D=max(1, g(e2 + '.d', 550)), E2S=g(e2 + '.s', .35), E2R=max(1, g(e2 + '.r', 200)))
    # LFOs
    for n in (1, 2):
        l = f'l{n}'
        out.update({f'L{n}SHAPE': int(min(6, g(l + '.shape'))), f'L{n}RATE': max(.02, min(30, g(l + '.rate', 4))),
                    f'L{n}SYNC': 0 if int(g(l + '.sync')) == 0 else div_of(g(l + '.sync')) + 1,
                    f'L{n}RETRIG': 1 if int(g(l + '.mode')) == 0 else 0, f'L{n}FADE': g(l + '.fade')})
    # matrix
    k = 1
    src = dict(SRC)
    if e1_src: src['e1'] = 3
    for s in pp['slots']:
        if k > 6: break
        if s['s'] in src and s['d'] in DST:
            d, sc = DST[s['d']]
            out.update({f'M{k}S': src[s['s']], f'M{k}D': d, f'M{k}A': round(max(-1, min(1, s['a'] * sc)), 3)}); k += 1
    # the trance gate and the sidechain pump: LFO 2 on the level, in time
    gate = next((n for c in ch_all(pp) for n in c if n.get('on') and n['type'] in ('tgate', 'pump')), None)
    if gate and k <= 6:
        gp = gate['p']; dv = [8, 5, 2, 0, 3, 1, 6, 9, 7, 4, 10, 11][int(gp.get('div', 4 if gate['type'] == 'tgate' else 2)) % 12]
        if gate['type'] == 'tgate': out.update(L2SHAPE=4, L2SYNC=dv + 1, L2RETRIG=0); amt = -.5 * gp.get('depth', 1)
        else: out.update(L2SHAPE=2, L2SYNC=dv + 1, L2RETRIG=0); amt = -.5 * gp.get('depth', .8)
        out.update({f'M{k}S': 2, f'M{k}D': 5, f'M{k}A': round(amt, 3)}); k += 1
    # voice
    out.update(POLY=int(max(1, min(8, g('poly', 32)))), VMODE=int(g('vmode')), GLIDE=g('glide'), BENDR=int(g('bendr', 2)), TEMPO=g('bpm', 140))
    # FX: the first layer's chain, the sends, the master chain
    ch = pp['chains']; first = {n['type']: n for n in ch.get('t0', []) if n.get('on')}
    mst = {n['type']: n for n in ch.get('mst', []) if n.get('on')}
    if 'eq' in first: out['LOWCUT'] = max(10, min(500, first['eq']['p'].get('hp', 20)))
    if 'chorus' in first:
        c = first['chorus']['p']; out.update(CHMIX=c.get('mix', .5), CHRATE=max(.05, min(5, c.get('rate', .6))), CHDEPTH=c.get('depth', .5), CHMODE=min(2, int(c.get('mode', 0))))
    if 'dist' in first and out.get('FTYPE', 'Off') != 'Off':
        # the plugin's track distortion comes before its filter: the filter's own drive here, so the filter tames it
        dn = first['dist']['p']; out['FDRIVE'] = round(min(1, dn.get('drive', 12) / 24 * dn.get('mix', 1) * 1.5), 3)
    elif 'dist' in first or 'dist' in mst:
        dn = (first.get('dist') or mst['dist'])['p']; out.update(DRV=round(min(1, dn.get('drive', 12) / 30), 3), DRVMIX=dn.get('mix', 1))
    s1 = max(g('bus.t0.s1'), g('bus.t1.s1')); s2 = max(g('bus.t0.s2'), g('bus.t1.s2'))
    for n in ch.get('x1', []):
        if n.get('on') and n['type'] == 'verb':
            v = n['p']; out.update(RVMIX=round(min(1, s1 * 1.6), 3), RVSIZE=round(math.sqrt(max(0, (v.get('decay', 3) - .3) / 8)), 3),
                                   RVDAMP=round(max(0, min(1, 1 - (v.get('damp', 6000) - 1500) / 16000)), 3), RVPRE=min(100, v.get('pre', 10)), RVLOCUT=max(20, min(1000, v.get('lc', 200))))
    for n in ch.get('x2', []):
        if n.get('on') and n['type'] == 'delay':
            v = n['p']; out.update(DLMIX=round(min(1, s2 * 1.4), 3), DLDIV=div_of(v.get('syncl', 11)), DLFB=min(.95, v.get('fb', .4)),
                                   DLTONE=round(max(0, min(1, (v.get('hc', 8000) - 1500) / 14000)), 3), DLPING=1 if int(v.get('mode', 0)) in (0, 1) else 0)
    if 'split' in mst or 'split' in first: out['MONOB'] = 120
    if any(t in mst for t in ('maxi', 'comp', 'dmaster', 'mbc')): out['MB'] = 1
    if 'squeeze' in mst or 'squeeze' in first: out['OTT'] = (mst.get('squeeze') or first['squeeze'])['p'].get('depth', .6) * .6
    if 'exciter' in mst: out['EQHI'] = 2
    # the arp
    if g('arp.on'):
        out.update(ARP=1, ARPORD={0: 0, 1: 1, 2: 2, 3: 5, 4: 4, 5: 6, 6: 2, 7: 8, 8: 9, 9: 4, 10: 11, 11: 10}.get(int(g('arp.mode')), 0),
                   ARPDIV={0: 8, 1: 5, 2: 2, 3: 0, 4: 3, 5: 1}.get(int(g('arp.rate', 2)), 2), ARPOCT=int(max(1, min(4, g('arp.oct', 1)))),
                   ARPGATE=g('arp.gate', .6), ARPSWING=g('arp.swing'), ARPLATCH=1 if g('arp.hold') else 0)
    return out

FREE = {  # name: (lo, hi, step, kind)
    'CUT': (20, 20000, 1.0, 'log'), 'RES': (0, 1, .15, 'lin'), 'FENV': (-1, 1, .15, 'lin'),
    'LEVEL': (0.05, 1, .15, 'lin'), 'BLEVEL': (0, 1, .15, 'lin'), 'UDET': (0, 1, .1, 'lin'), 'BUDET': (0, 1, .1, 'lin'),
    'USPREAD': (0, 1, .2, 'lin'), 'SUB': (0, 1, .15, 'lin'), 'NOISE': (0, 1, .1, 'lin'),
    'EQLO': (-12, 12, 3, 'lin'), 'EQMID': (-12, 12, 3, 'lin'), 'EQMF': (200, 8000, 1.0, 'log'), 'EQHI': (-12, 12, 3, 'lin'),
    'LOWCUT': (10, 500, 1.0, 'log'), 'CHMIX': (0, 1, .15, 'lin'), 'RVMIX': (0, 1, .1, 'lin'), 'RVSIZE': (0, 1, .15, 'lin'),
    'DLMIX': (0, 1, .1, 'lin'), 'WIDTH': (0, 2, .25, 'lin'), 'DRV': (0, 1, .15, 'lin'), 'FDRIVE': (0, 1, .15, 'lin'),
    'ATK': (.5, 10000, 1.0, 'log'), 'DEC': (1, 10000, 1.0, 'log'), 'SUS': (0, 1, .15, 'lin'), 'REL': (1, 15000, 1.0, 'log'),
}

def port(item):
    name, cat = item
    bank = {p['name']: p for p in json.load(open(os.path.join(M.PLUGIN, 'data/presets.json')))}
    pp = bank[name]
    defaults = json.load(open('/tmp/wwjs/defaults.json'))
    p = translate(pp, defaults)
    if name in FIX and 'OCT_ALL' in FIX[name]: p['OCT'] = p.get('OCT', 0) + FIX[name]['OCT_ALL']
    pat = M.PAT[cat]
    T = M.target(name, pat, FIX.get(name, {}).get('plugin'))
    d0 = M.distance(M.render(p, pat, f'/tmp/port_{os.getpid()}.f32'), T)[0]
    free = {k: v for k, v in FREE.items() if k in p or k in ('EQLO', 'EQMID', 'EQMF', 'EQHI', 'WIDTH', 'LOWCUT', 'CHMIX', 'RVMIX', 'DLMIX')}
    for k in ('EQLO', 'EQMID', 'EQHI', 'CHMIX', 'RVMIX', 'DLMIX'): p.setdefault(k, 0)
    p.setdefault('EQMF', 1500); p.setdefault('WIDTH', 1); p.setdefault('LOWCUT', 20)
    log = []
    best, bd = M.tune(p, pat, T, free, rounds=3, log=log.append) if name != 'Init' else (p, d0)
    best = {k: v for k, v in best.items() if not (k in ('EQLO', 'EQMID', 'EQHI', 'CHMIX', 'RVMIX', 'DLMIX') and abs(v) < .01) and not (k == 'WIDTH' and v == 1) and not (k == 'LOWCUT' and v <= 20)}
    return dict(name=name, cat=cat, ref=name, before=round(d0, 2), after=round(bd, 2), p=best)

if __name__ == '__main__':
    args = sys.argv[1:]; jobs = 2
    if args[:1] == ['--jobs']: jobs = int(args[1]); args = args[2:]
    items = [b for b in BANK if not args or b[0] in args]
    with mp.Pool(jobs) as pool:
        res = []
        for r in pool.imap(port, items):
            print(f"{r['name']:24s} {r['before']:6.2f} -> {r['after']:6.2f}", flush=True); res.append(r)
    out = os.path.join(M.ROOT, 'presets/ported.json')
    old = json.load(open(out)) if os.path.exists(out) and args else []
    keep = [o for o in old if o['name'] not in {r['name'] for r in res}]
    json.dump(keep + res, open(out, 'w'), indent=1)
    print('wrote', out)
