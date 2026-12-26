import os, sys, json, subprocess, math
os.environ.setdefault('MIR_DATASETS', os.path.expanduser('~/datasets/mir'))
WORK = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(WORK)) if os.path.basename(WORK) == 'v3' else os.path.dirname(WORK)
sys.path.insert(0, os.path.join(REPO, 'bench'))
import eval as ev
BENCH = os.path.join(REPO, 'build', 'tempokey-bench.exe')

def run(name, tag='base', extra=(), threads=3):
    its = [x for x in ev.items(name) if os.path.exists(ev.pcm(name, x[0]))]
    out = os.path.join(WORK, f'{tag}_{name}.tsv')
    if not os.path.exists(out):
        lst = os.path.join(WORK, f'{name}.list')
        with open(lst, 'w', encoding='utf-8') as f:
            for i, *_ in its:
                f.write(f'{i}\t{ev.pcm(name, i)}\n')
        r = subprocess.run([BENCH, '--list', lst, '--threads', str(threads), *extra], capture_output=True,
                           text=True, check=True, creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        open(out, 'w').write(r.stdout)
    res = {}
    for line in open(out):
        f = line.rstrip('\n').split('\t')
        res[f[0]] = {'bpm': float(f[1]), 'conf': float(f[2]), 'key': (int(f[3]), int(f[4])) if int(f[3]) >= 0 else None,
                     'strength': float(f[5])}
    return its, res

def genre(name, i):
    d = {'key': 'gs-key', 'tempo': 'gs-tempo', 'tempo1': 'gs-tempo', 'dev': 'gs-mtg-key'}.get(name)
    if not d: return 'hip-hop'
    p = os.path.join(ev.ROOT, d, 'annotations', 'genre', f'{i}.LOFI.genre')
    return open(p, encoding='utf-8').read().strip() if os.path.exists(p) else '?'

OCT = {'x1': 1, 'x2': 2, 'x1/2': .5, 'x3': 3, 'x1/3': 1/3, 'x3/2': 1.5, 'x2/3': 2/3, 'x4/3': 4/3, 'x3/4': .75}
def ratio_class(bpm, ref):
    for k, f in OCT.items():
        if abs(bpm - ref * f) <= 0.04 * ref * f: return k
    return 'miss'

def key_class(est, ref):
    if est is None: return 'none'
    (k, s), (rk, rs) = est, ref
    if (k, s) == (rk, rs): return 'exact'
    if s == rs and (k - rk) % 12 == 7: return 'fifth up'
    if s == rs and (k - rk) % 12 == 5: return 'fifth down'
    if s != rs and ((rs == 0 and k == (rk + 9) % 12) or (rs == 1 and k == (rk + 3) % 12)): return 'relative'
    if s != rs and k == rk: return 'parallel'
    return 'other'

def mtg_tempo():
    """id -> (bpm, genre): Schreiber's annotations of GiantSteps MTG (CC BY 4.0), our tempo dev set."""
    out = {}
    for line in open(os.path.join(ev.ROOT, 'extra', 'tempo-cnn-labels', 'x', 'giantsteps-mtg-tempo.tsv'), encoding='utf-8'):
        f = line.rstrip('\n').split('\t')
        out[f[0]] = (float(f[1]), f[3] if len(f) > 3 else '?')
    return out

def overlapping():
    """Training/dev ids ("set/id") that sound like a test track (fingerprint.py, >= 25 aligned hashes)."""
    out = set()
    for tag in ('dev', 'ball', 'gtz', 'fma', 'beats'):
        p = os.path.join(WORK, f'overlap_{tag}.tsv')
        if os.path.exists(p):
            out |= {line.split('\t')[0] for line in open(p)}
    return out

def base_tempo(name):
    """id -> the present detector's BPM for a list in work/ (cached in base_<name>.tsv)."""
    out = os.path.join(WORK, f'base_{name}.tsv')
    if not os.path.exists(out):
        r = subprocess.run([BENCH, '--list', os.path.join(WORK, f'{name}.list'), '--threads', '1', '--only', 'tempo'],
                           capture_output=True, text=True, check=True, creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        open(out, 'w').write(r.stdout)
    return {l.split('\t')[0]: float(l.split('\t')[1]) for l in open(out)}

def labels(name):
    """id -> (bpm or None, key or None, group) for the training/dev sets."""
    if name == 'mtg':
        return {i: (b, None, g) for i, (b, g) in mtg_tempo().items() if f'dev/{i}' not in overlapping()}
    out = {}
    for line in open(os.path.join(ev.ROOT, 'cache', name, 'labels.tsv'), encoding='utf-8'):
        f = line.rstrip('\n').split('\t')
        if f'{name}/{f[0]}' in overlapping():
            continue
        if name == 'beats':
            out[f[0]] = (float(f[1]) if f[5] == '1' or f[4] == '1' else None, ev.parse_key(f[2]) if f[4] == '1' else None, f[3])
        else:
            out[f[0]] = (float(f[1]) if f[1] else None, ev.parse_key(f[2]), f[3])
    return out

def mel(name, i):
    import numpy as np
    d = 'dev' if name == 'mtg' else name
    return np.fromfile(os.path.join(ev.ROOT, 'mel', d, f'{i}.f32'), dtype=np.float32).reshape(-1, 40)
