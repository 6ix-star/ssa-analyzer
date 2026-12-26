"""The one run of the frozen models on the test sets; writes charts.json and test_report.txt."""
import json, math, os, sys
from collections import Counter
from common import *

COMP = os.path.join(ev.ROOT, 'cache', 'comp')
NICE = {'madmom': 'madmom', 'beatthis': 'beat_this', 'deeprhythm': 'DeepRhythm', 'keyfinder': 'libKeyFinder',
        'ess_key_edmm': 'Essentia edmm', 'ess_key_edma': 'Essentia edma', 'ess_key_bgate': 'Essentia bgate',
        'ess_rhythm': 'Essentia RhythmExtractor', 'ess_percival': 'Essentia Percival'}

def wilson(k, n):
    z = 1.96; p = k / n; d = 1 + z * z / n
    c = (p + z * z / (2 * n)) / d; h = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / d
    return [round(100 * (c - h), 1), round(100 * (c + h), 1)]

def metric(res, its, what):
    """id -> score in 0..1"""
    out = {}
    for i, _, key, bpm in its:
        r = res.get(i)
        if what in ('key', 'mirex'):
            if key:
                est = tuple(r['key']) if r and r.get('key') else None
                out[i] = float(est == key) if what == 'key' else ev.key_points(est, key)
        elif bpm:
            e = r.get('bpm') if r else None
            if what == 'acc1': out[i] = float(bool(e) and ev.tempo_hits(e, bpm)[0])
            if what == 'acc2': out[i] = float(bool(e) and ev.tempo_hits(e, bpm)[1])
            if what == 'exact': out[i] = float(bool(e) and abs(e - bpm) <= 0.5)
    return out

# (set for the labels, run whose audio it shares, metrics)
SETS = [('key', 'key', 'GiantSteps Key', ['key', 'mirex']),
        ('tempo', 'tempo', 'GiantSteps Tempo v2', ['acc1', 'acc2', 'exact']),
        ('tempo1', 'tempo', 'GiantSteps Tempo v1', ['acc1', 'acc2', 'exact']),
        ('hiphop', 'hiphop', 'GTZAN hip-hop', ['key', 'mirex', 'acc1', 'acc2', 'exact'])]

new = {n: run(n, tag='final', threads=2)[1] for n in ('key', 'tempo', 'hiphop')}
report = {'measured': '2026-12-26', 'source': 'every figure measured by us, on the same audio and labels', 'sets': {}}
lines = []
for name, audio, title, metrics in SETS:
    its = [x for x in ev.items(name) if os.path.exists(ev.pcm(name, x[0]))]
    old = run(name, tag='base')[1]
    cur = new[audio]
    comp = {}
    for tool in NICE:
        p = os.path.join(COMP, f'{"tempo" if name == "tempo1" else name}.{tool}.json')
        if os.path.exists(p):
            comp[tool] = json.load(open(p))
    for m in metrics:
        a, b = metric(old, its, m), metric(cur, its, m)
        n = len(a); e = {'n': n, 'before': round(100 * sum(a.values()) / n, 1), 'after': round(100 * sum(b.values()) / n, 1), 'measured_by_us': True}
        if m != 'mirex':
            won = [i for i in a if b[i] > a[i]]; lost = [i for i in a if b[i] < a[i]]
            e.update(before_ci95=wilson(sum(a.values()), n), after_ci95=wilson(sum(b.values()), n),
                     gained=len(won), lost=len(lost), p=float(f'{ev.mcnemar(len(won), len(lost)):.2g}'), lost_ids=sorted(lost))
        e['competitors'] = {}
        for tool, res in comp.items():
            has = any(r.get('key') for r in res.values()) if m in ('key', 'mirex') else any(r.get('bpm') for r in res.values())
            if not has: continue
            c = metric(res, its, m)
            v = {'value': round(100 * sum(c.values()) / n, 1), 'measured_by_us': True}
            if m != 'mirex':
                x = sum(b[i] > c[i] for i in b); y = sum(c[i] > b[i] for i in b)
                v.update(ours_only=x, theirs_only=y, p=float(f'{ev.mcnemar(x, y):.2g}'))
            e['competitors'][NICE[tool]] = v
        report['sets'].setdefault(title, {})[m] = e
        lines.append(f'{title:22s} {m:6s} n={n} {e["before"]} -> {e["after"]}' + (f'  +{e["gained"]}/-{e["lost"]} p={e["p"]}' if 'p' in e else ''))
        lines.append('    ' + ', '.join(f'{k} {v["value"]}' + (f' (p={v["p"]})' if 'p' in v else '') for k, v in e['competitors'].items()))
    # where it got better and worse
    for m in ('key', 'acc1'):
        if m in metrics and name != 'tempo1':
            a, b = metric(old, its, m), metric(cur, its, m)
            g = Counter(genre(name, i) for i in a); won = Counter(genre(name, i) for i in a if b[i] > a[i]); lost = Counter(genre(name, i) for i in a if b[i] < a[i])
            lines.append(f'  {m} by genre: ' + ', '.join(f'{k} n={g[k]} +{won[k]}/-{lost[k]}' for k, _ in g.most_common(10)))
    tp = [(ratio_class(cur[i]['bpm'], b), ratio_class(old[i]['bpm'], b), b) for i, _, _, b in its if b and name != 'key']
    if tp:
        lines.append('  tempo errors after: ' + str(dict(Counter(t[0] for t in tp))))
        bands = lambda b: '<90' if b < 90 else '90-115' if b < 115 else '115-135' if b < 135 else '135-155' if b < 155 else '155-180' if b < 180 else '180+'
        for bd in ('<90', '90-115', '115-135', '135-155', '155-180', '180+'):
            s = [t for t in tp if bands(t[2]) == bd]
            if s:
                lines.append(f'    ref {bd:8s} n={len(s)} acc1 {100*sum(t[1]=="x1" for t in s)/len(s):.0f} -> {100*sum(t[0]=="x1" for t in s)/len(s):.0f}')
    kk = [key_class(cur[i]['key'], k) for i, _, k, _ in its if k]
    if kk:
        lines.append('  key errors after: ' + str(dict(Counter(kk))))
# how much of the rest is the labels
v2 = {i: b for i, _, _, b in ev.items('tempo') if b}; v1 = {i: b for i, _, _, b in ev.items('tempo1') if b}
ids = [i for i in v2 if i in v1 and i in new['tempo']]
agree = sum(ev.tempo_hits(v1[i], v2[i])[0] for i in ids)
wrong = [i for i in ids if not ev.tempo_hits(new['tempo'][i]['bpm'], v2[i])[0]]
ceil = {'tracks': len(ids), 'v1_agrees_with_v2_acc1': round(100 * agree / len(ids), 1), 'our_misses_on_v2': len(wrong),
        'of_which_right_by_v1': sum(ev.tempo_hits(new['tempo'][i]['bpm'], v1[i])[0] for i in wrong),
        'of_which_half_or_double_or_third': sum(ev.tempo_hits(new['tempo'][i]['bpm'], v2[i])[1] for i in wrong)}
report['label_ceiling_tempo'] = ceil
lines.append(f'ceiling tempo: {ceil}')
json.dump(report, open('charts.json', 'w'), indent=1)
open('test_report.txt', 'w').write('\n'.join(lines) + '\n')
print('\n'.join(lines))
