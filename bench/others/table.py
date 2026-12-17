# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Scores of ssa-analyzer and every other tool in cache/comp, with paired McNemar tests against ours.
usage: MIR_DATASETS=... python bench/others/table.py"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import eval as ev

TOOLS = {'key': ['madmom', 'ess_key_edmm', 'ess_key_bgate', 'ess_key_edma', 'keyfinder'],
         'hiphop': ['madmom', 'ess_key_edmm', 'ess_key_bgate', 'ess_key_edma', 'keyfinder',
                    'ess_rhythm', 'ess_percival', 'beatthis', 'deeprhythm'],
         'tempo': ['madmom', 'ess_rhythm', 'ess_percival', 'beatthis', 'deeprhythm'],
         'tempo1': ['madmom', 'ess_rhythm', 'ess_percival', 'beatthis', 'deeprhythm']}


def load(name, tool):
    p = os.path.join(ev.ROOT, 'cache', 'comp', f'{"tempo" if name == "tempo1" else name}.{tool}.json')
    return json.load(open(p)) if os.path.exists(p) else None


def hits(its, res, what):
    out = {}
    for i, _, key, bpm in its:
        r = res.get(i)
        if r is None:
            continue
        if what == 'key' and key:
            out[i] = bool(r['key']) and tuple(r['key']) == key
        elif what == 'acc1' and bpm:
            out[i] = ev.tempo_hits(r['bpm'], bpm)[0]
        elif what == 'half' and bpm:
            out[i] = ev.tempo_hits(r['bpm'], bpm)[2]
    return out


for name, tools in TOOLS.items():
    its, mine = ev.ours(name)
    whats = ['key'] if name == 'key' else ['acc1', 'half'] if name.startswith('tempo') else ['key', 'acc1', 'half']
    print(f'\n== {name}  ours: {ev.score(its, mine)}')
    for t in tools:
        res = load(name, t)
        if res is None:
            print(f'  {t:14s} (not run)')
            continue
        s = ev.score(its, res)
        parts = []
        for w in whats:
            a, b = hits(its, mine, w), hits(its, res, w)
            if w == 'key' and not any(r.get('key') for r in res.values()):
                continue
            if w != 'key' and not any(r.get('bpm') for r in res.values()):
                continue
            x = sum(a[i] and not b.get(i, False) for i in a)
            y = sum(b.get(i, False) and not a[i] for i in a)
            parts.append(f'{w}: ours-only {x} / theirs-only {y}, p={ev.mcnemar(x, y):.2g}')
        s = {k: v for k, v in s.items() if v}
        print(f'  {t:14s} {s}  |  ' + '; '.join(parts))
