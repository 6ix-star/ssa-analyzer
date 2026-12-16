# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Tempo and key benchmark: ssa-analyzer against Essentia on audio with known answers.

Datasets live under $MIR_DATASETS (layout in bench/README.md):
  dev     GiantSteps MTG Key, curated labels only. Everything was tuned here.
  key     GiantSteps Key (Knees et al., ISMIR 2015). Test only.
  tempo   GiantSteps Tempo, v2 labels (Schreiber & Müller). Test only.
  tempo1  GiantSteps Tempo, v1 labels (Beatport), for the within-0.5-BPM score.
  hiphop  GTZAN hip-hop with the Kraft/Lerch keys and Marchand tempo labels.

  python eval.py cache                 decode every set once (16-bit mono, 11025 Hz)
  python eval.py ours key              run ssa-analyzer, print the scores
  python eval.py essentia key          run Essentia (pip install essentia), cached per set
  python eval.py compare key           both side by side, with McNemar's test

Key: exact and the MIREX weighting (fifth 0.5, relative 0.3, parallel 0.2).
Tempo: Accuracy1 (within 4%), Accuracy2 (also at x2, x3, x1/2, x1/3), and within
0.5 BPM — the one that matters when a DAW sets its tempo from the answer.
"""
import concurrent.futures as cf
import json
import math
import os
import re
import subprocess
import sys

ROOT = os.environ.get('MIR_DATASETS')
HERE = os.path.dirname(os.path.abspath(__file__))
BENCH = os.environ.get('TEMPOKEY_BENCH', os.path.join(HERE, '..', 'build', 'tempokey-bench'))
FFMPEG = os.environ.get('FFMPEG', 'ffmpeg')
NAMES = {'C': 0, 'B#': 0, 'C#': 1, 'Db': 1, 'D': 2, 'D#': 3, 'Eb': 3, 'E': 4, 'Fb': 4, 'E#': 5, 'F': 5,
         'F#': 6, 'Gb': 6, 'G': 7, 'G#': 8, 'Ab': 8, 'A': 9, 'A#': 10, 'Bb': 10, 'B': 11, 'Cb': 11}


def parse_key(s):
    m = re.match(r'\s*([A-G][#b]?)\s+(major|minor)\b', s or '', re.I)
    if not m or m.group(1) not in NAMES:
        return None
    return NAMES[m.group(1)], 0 if m.group(2).lower() == 'major' else 1


def read(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read().strip()


def items(name):
    """[(id, audio path, (key, scale) or None, bpm or None)]"""
    out = []
    if name == 'dev':
        d = os.path.join(ROOT, 'gs-mtg-key')
        bpm = {}
        for line in read(os.path.join(d, 'annotations', 'beatport_metadata.txt')).splitlines()[1:]:
            f = line.split('\t')
            if len(f) >= 7 and re.match(r'^\d+(\.\d+)?$', f[6].strip()):
                bpm[f[0]] = float(f[6])
        for line in read(os.path.join(d, 'annotations', 'annotations.txt')).splitlines()[1:]:
            f = line.split('\t')
            mp3 = os.path.join(d, 'audio', f'{f[0]}.LOFI.mp3')
            if os.path.exists(mp3):
                out.append((f[0], mp3, parse_key(f[1]), bpm.get(f[0])))
    elif name == 'key':
        d = os.path.join(ROOT, 'gs-key')
        for fn in sorted(os.listdir(os.path.join(d, 'audio'))):
            i = fn.split('.')[0].split(' ')[0]   # Beatport's 123.LOFI.mp3 or Zenodo's "123 Artist - Title.mp3"
            label = os.path.join(d, 'annotations', 'key', f'{i}.LOFI.key')
            k = parse_key(read(label)) if os.path.exists(label) else None
            if k:
                out.append((i, os.path.join(d, 'audio', fn), k, None))
    elif name in ('tempo', 'tempo1'):
        # v2 is crowd-tapped and the reference for the metrical level, but a tap rounds:
        # 140 reads 139 or 142. v1 (Beatport) carries the exact BPM.
        d = os.path.join(ROOT, 'gs-tempo')
        ver = 'annotations_v2' if name == 'tempo' else 'annotations'
        for fn in sorted(os.listdir(os.path.join(d, 'audio'))):
            i = fn.split('.')[0]
            label = os.path.join(d, ver, 'tempo', f'{i}.LOFI.bpm')
            if fn.endswith('.mp3') and os.path.exists(label):
                v = float(read(label).split()[0])
                if v > 0:
                    out.append((i, os.path.join(d, 'audio', fn), None, v))
    elif name == 'hiphop':
        for n in range(100):
            i = f'{n:05d}'
            wav = os.path.join(ROOT, 'gtzan', 'hiphop', f'hiphop.{i}.wav')
            key_label = os.path.join(ROOT, 'gtzan-key', 'hiphop', f'hiphop.{i}.lerch.txt')
            tempo_label = os.path.join(ROOT, 'gtzan-tempo', f'gtzan_hiphop_{i}.bpm')
            if not os.path.exists(wav):
                continue
            k = int(read(key_label)) if os.path.exists(key_label) else -1
            key = ((k % 12 + 9) % 12, k // 12) if k >= 0 else None   # labels count from A
            bpm = float(read(tempo_label).split()[0]) if os.path.exists(tempo_label) else None
            out.append((i, wav, key, bpm))
    elif name == 'synth':
        # Synthetic progressions in known keys (synth_keys.py), already PCM in the cache.
        d = os.path.join(ROOT, 'cache', 'synth')
        for line in read(os.path.join(d, 'labels.tsv')).splitlines():
            i, label = line.split('\t')
            out.append((i, os.path.join(d, f'{i}.s16'), parse_key(label), None))
    else:
        sys.exit(f'unknown set {name}')
    return out


def cache_dir(name):
    return os.path.join(ROOT, 'cache', 'tempo' if name == 'tempo1' else name)


def pcm(name, i):
    return os.path.join(cache_dir(name), f'{i}.s16')


SOURCES = {'dev': 'gs-mtg-key', 'key': 'gs-key', 'tempo': 'gs-tempo', 'hiphop': 'gtzan'}


def cache():
    jobs = []
    for name in ('dev', 'key', 'tempo', 'hiphop'):
        if not os.path.isdir(os.path.join(ROOT, SOURCES[name])):
            print(f'{name}: no {SOURCES[name]}/, skipped')
            continue
        os.makedirs(cache_dir(name), exist_ok=True)
        jobs += [(src, pcm(name, i)) for i, src, _, _ in items(name) if not os.path.exists(pcm(name, i))]

    def decode(job):
        src, dst = job
        # The downmix is stated explicitly: ffmpeg's -ac 1 gain depends on the output format.
        r = subprocess.run([FFMPEG, '-v', 'error', '-y', '-i', src, '-af', 'pan=mono|c0=0.5*c0+0.5*c1',
                            '-ar', '11025', '-f', 's16le', dst + '.part'], capture_output=True)
        if r.returncode == 0:
            os.replace(dst + '.part', dst)
        return r.returncode

    with cf.ThreadPoolExecutor(8) as ex:
        codes = list(ex.map(decode, jobs))
    print(f'decoded {codes.count(0)} of {len(jobs)}')


def ours(name, args=()):
    its = [x for x in items(name) if os.path.exists(pcm(name, x[0]))]
    lst = os.path.join(ROOT, 'cache', f'{name}.list')
    with open(lst, 'w', encoding='utf-8') as f:
        for i, *_ in its:
            f.write(f'{i}\t{pcm(name, i)}\n')
    cmd = [BENCH, '--list', lst]
    for a in args:
        if a.startswith('only='):
            cmd += ['--only', a[5:]]
        elif a == 'dump':
            cmd += ['--dump']
        elif a.startswith('spec='):
            cmd += ['--spec', a[5:]]
        elif a.startswith('weights='):
            cmd += ['--weights', a[8:]]
        else:
            cmd += ['--set', a]
    res = {}
    for line in subprocess.run(cmd, capture_output=True, text=True, check=True).stdout.splitlines():
        f = line.split('\t')
        res[f[0]] = {'bpm': float(f[1]), 'conf': float(f[2]),
                     'key': (int(f[3]), int(f[4])) if int(f[3]) >= 0 else None, 'strength': float(f[5])}
        if len(f) >= 31:
            res[f[0]]['chroma'] = [float(v) for v in f[7:31]]
    return its, res


def essentia(name):
    """RhythmExtractor2013 (multifeature) and KeyExtractor with the `braw` profile, which
    scored best of Essentia's profiles on beats; audio at 44.1 kHz, as Essentia expects."""
    path = os.path.join(ROOT, 'cache', f'{name}.essentia.json')
    if os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    import essentia.standard as es
    rhythm, keyx = es.RhythmExtractor2013(method='multifeature'), es.KeyExtractor(profileType='braw')
    key_only = os.environ.get('ESSENTIA_KEY_ONLY') == '1'   # the rhythm extractor is the slow part
    res = {}
    for i, src, *_ in items(name):
        audio = es.MonoLoader(filename=src, sampleRate=44100)()
        bpm = 0.0 if key_only else rhythm(audio)[0]
        key, scale, strength = keyx(audio)
        res[i] = {'bpm': float(bpm), 'key': parse_key(f'{key} {scale}'), 'strength': float(strength)}
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(res, f)
    return res


def key_points(est, ref):
    if not est:
        return 0.0
    (k, s), (rk, rs) = est, ref
    if (k, s) == (rk, rs):
        return 1.0
    if s == rs and (k - rk) % 12 in (5, 7):
        return 0.5
    if s != rs and ((rs == 0 and k == (rk + 9) % 12) or (rs == 1 and k == (rk + 3) % 12)):
        return 0.3
    if s != rs and k == rk:
        return 0.2
    return 0.0


def tempo_hits(bpm, ref):
    near = lambda f: abs(bpm - ref * f) <= 0.04 * ref * f
    return near(1), any(near(f) for f in (1, 2, 3, 0.5, 1 / 3)), abs(bpm - ref) <= 0.5


def score(its, res):
    keys, tempos = [], []
    for i, _, key, bpm in its:
        r = res.get(i)
        if r is None:
            continue
        if key:
            keys.append(key_points(tuple(r['key']) if r['key'] else None, key))
        if bpm:
            tempos.append(tempo_hits(r['bpm'], bpm))
    s = {}
    if keys:
        s['key_n'] = len(keys)
        s['key_exact'] = round(100 * sum(p == 1.0 for p in keys) / len(keys), 1)
        s['key_mirex'] = round(100 * sum(keys) / len(keys), 1)
    if tempos and any(r.get('bpm') for r in res.values()):
        s['tempo_n'] = len(tempos)
        for j, label in enumerate(('acc1', 'acc2', 'within_0.5')):
            s[label] = round(100 * sum(t[j] for t in tempos) / len(tempos), 1)
    return s


def mcnemar(a_only, b_only):
    """Exact two-sided McNemar test on the discordant pairs."""
    n, k = a_only + b_only, min(a_only, b_only)
    if n == 0:
        return 1.0
    return min(1.0, 2 * sum(math.comb(n, i) for i in range(k + 1)) / 2 ** n)


def discordant(its, a, b):
    rows = []
    for i, _, key, bpm in its:
        if i not in a or i not in b:
            continue
        if key:
            hit = lambda r: bool(r['key']) and tuple(r['key']) == key
            rows.append(('key', hit(a[i]), hit(b[i])))
        if bpm:
            rows.append(('tempo', tempo_hits(a[i]['bpm'], bpm)[2], tempo_hits(b[i]['bpm'], bpm)[2]))
    for what in ('key', 'tempo'):
        sel = [r for r in rows if r[0] == what]
        if sel:
            x, y = sum(r[1] and not r[2] for r in sel), sum(r[2] and not r[1] for r in sel)
            label = 'exact key' if what == 'key' else 'within 0.5 BPM'
            print(f'{label}: only ours {x}, only essentia {y}, McNemar p = {mcnemar(x, y):.4g}')


WEIGHTS = os.path.join(ROOT or '.', 'cache', 'weights.txt')


def main():
    if not ROOT:
        sys.exit('set MIR_DATASETS to the folder with the datasets (see bench/README.md)')
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    name = sys.argv[2] if len(sys.argv) > 2 else 'dev'
    if cmd == 'cache':
        cache()
    elif cmd == 'ours':
        its, res = ours(name, sys.argv[3:])
        print(json.dumps(score(its, res)))
    elif cmd == 'essentia':
        print(json.dumps(score(items(name), essentia(name))))
    elif cmd == 'compare':
        its, mine = ours(name, sys.argv[3:])
        ess = essentia(name)
        print('ours    ', json.dumps(score(its, mine)))
        print('essentia', json.dumps(score(its, {i: ess[i] for i, *_ in its if i in ess})))
        discordant(its, mine, ess)
    else:
        print(__doc__)


if __name__ == '__main__':
    main()
