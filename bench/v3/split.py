from common import *
from collections import Counter, defaultdict

def show(c, n):
    return ', '.join(f'{k} {v} ({100*v/n:.1f}%)' for k, v in c.most_common())

for name in ('dev', 'key', 'tempo', 'tempo1', 'hiphop'):
    its, res = run(name)
    print(f'== {name}: {json.dumps(ev.score(its, res))}')
    keys = [(i, key_class(res[i]['key'], k), genre(name, i)) for i, _, k, _ in its if k]
    if keys:
        print(' key:', show(Counter(c for _, c, _ in keys), len(keys)))
        by = defaultdict(Counter)
        for _, c, g in keys: by[g][c] += 1
        for g, c in sorted(by.items(), key=lambda x: -sum(x[1].values()))[:10]:
            n = sum(c.values()); print(f'   {g:22s} n={n:3d} exact {100*c["exact"]/n:.0f}%  ', show(Counter({k: v for k, v in c.items() if k != "exact"}), n))
    tp = [(i, ratio_class(res[i]['bpm'], b), genre(name, i), b, res[i]['bpm']) for i, _, _, b in its if b]
    if tp:
        print(' tempo:', show(Counter(t[1] for t in tp), len(tp)))
        by = defaultdict(Counter); bb = defaultdict(Counter)
        for _, c, g, b, e in tp:
            by[g][c] += 1
            bb['<90' if b < 90 else '90-115' if b < 115 else '115-135' if b < 135 else '135-155' if b < 155 else '155-180' if b < 180 else '180+'][c] += 1
        for title, d in (('genre', by), ('ref BPM', bb)):
            print('  by', title)
            for g, c in sorted(d.items(), key=lambda x: -sum(x[1].values()))[:12]:
                n = sum(c.values()); print(f'   {g:22s} n={n:3d} acc1 {100*c["x1"]/n:.0f}%  ', show(Counter({k: v for k, v in c.items() if k != "x1"}), n))
