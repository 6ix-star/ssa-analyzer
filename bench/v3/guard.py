import pickle, numpy as np
from tempo_net import *
cand = pickle.load(open('cand.pkl', 'rb'))
CM = [1, .5, 2/3, .75, 4/3, 1.5, 2]
rows = load(['mtg', 'ball', 'gtz']); p = np.load('cv_tempo_1.npy'); assert len(p) == len(rows)
def lowac(m, bpm):
    f = np.maximum(np.diff(m[:, :8].astype(np.float64), axis=0), 0).sum(1); f -= f.mean()
    lag = 60 * FPS / bpm; z = f @ f + 1e-9
    def at(l): return (f[:-l] @ f[l:]) / z * len(f) / (len(f) - l) if 0 < l < len(f) else 0
    return max(at(int(lag)), at(int(lag) + 1))
base = [cand[f'{r[0]}/{r[1]}'][0] for r in rows]
M = [[mass(p[k], base[k] * m) for m in CM] for k in range(len(rows))]
L = [(lowac(r[2], base[k]), lowac(r[2], 2 * base[k])) for k, r in enumerate(rows)]
def pick(k, stay, lo, hi, thr, low):
    v = cand[f'{rows[k][0]}/{rows[k][1]}']
    s = []
    for j, m in enumerate(CM):
        ok = m == 1 or (lo <= base[k] * m <= hi and v[1 + j] >= thr and (m != 2 or L[k][1] >= low * max(L[k][0], 0)))
        s.append(M[k][j] * (stay if m == 1 else 1) if ok else -1)
    return base[k] * CM[int(np.argmax(s))]
ok = lambda b, k: ratio_class(b, rows[k][3]) == 'x1'
S = {s: [k for k, r in enumerate(rows) if r[0] == s] for s in ('mtg', 'ball', 'gtz')}
S['hh'] = [k for k, r in enumerate(rows) if r[0] == 'mtg' and r[4] == 'Hip-Hop']
S['right70_115'] = [k for k in range(len(rows)) if ok(base[k], k) and 70 <= rows[k][3] <= 115]
def ev(*a):
    c = np.array([ok(pick(k, *a), k) for k in range(len(rows))])
    return ' '.join(f'{n} {100*c[v].mean():.1f}' for n, v in S.items())
print({n: len(v) for n, v in S.items()})
print('base', ' '.join(f'{n} {100*np.mean([ok(base[k],k) for k in v]):.1f}' for n, v in S.items()))
for hi in (500, 210, 195):
    for stay in (1.0, 1.5, 2.5):
        for thr in (0, .3, .6):
            for low in (0, .1, .3):
                if (thr and hi != 210) or (low and thr): continue
                print(f'hi {hi} stay {stay} thr {thr} low {low}:', ev(stay, 55, hi, thr, low))
print('lowac ratio probe / x2-wanted')
r = np.array([L[k][1] / max(L[k][0], 1e-6) for k in range(len(rows)) if ok(2 * base[k], k)])
print(len(r), np.percentile(r, [5, 10, 25, 50]))
for b in (85, 128, 140):
    m = np.fromfile(f'probe/d{b}.f32', np.float32).reshape(-1, 40); print(b, lowac(m, b), lowac(m, 2 * b))
