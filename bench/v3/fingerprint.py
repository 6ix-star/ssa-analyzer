"""Landmark audio fingerprints (spectral peak pairs) to find the same recording in two sets.
   python fingerprint.py build <tag> <list.tsv>   ;   python fingerprint.py match <query tag> <ref tags...>"""
import os, sys, pickle, collections
import numpy as np
from concurrent.futures import ProcessPoolExecutor
from scipy.ndimage import maximum_filter

WORK = os.path.dirname(os.path.abspath(__file__))
N, HOP = 1024, 256


def prints(path):
    x = np.fromfile(path, dtype=np.int16).astype(np.float32)
    if len(x) < N * 8:
        return np.zeros((0, 2), np.int64)
    fr = np.lib.stride_tricks.sliding_window_view(x, N)[::HOP] * np.hanning(N).astype(np.float32)
    s = np.log(np.abs(np.fft.rfft(fr, axis=1))[:, :400] + 1.0).astype(np.float32)
    peak = (s == maximum_filter(s, size=(21, 31))) & (s > np.median(s) + 1.5)
    t, f = np.nonzero(peak)
    keep = np.argsort(-s[t, f])[:int(len(s) * HOP / 11025 * 12)]   # 12 peaks a second
    order = np.argsort(t[keep], kind='stable')
    t, f = t[keep][order], f[keep][order]
    out = []
    for fan in range(1, 6):
        dt = t[fan:] - t[:-fan]
        ok = (dt > 0) & (dt < 256)
        h = (f[:-fan][ok].astype(np.int64) << 20) | (f[fan:][ok].astype(np.int64) << 8) | dt[ok]
        out.append(np.stack([h, t[:-fan][ok]], 1))
    return np.concatenate(out) if out else np.zeros((0, 2), np.int64)


def build(tag, lst):
    rows = [l.rstrip('\n').split('\t') for l in open(lst, encoding='utf-8')]
    with ProcessPoolExecutor(3) as ex:
        res = list(ex.map(prints, [p for _, p in rows], chunksize=4))
    pickle.dump({i: r for (i, _), r in zip(rows, res)}, open(os.path.join(WORK, f'fp_{tag}.pkl'), 'wb'))
    print(tag, len(rows))


def match(q, refs):
    index = collections.defaultdict(list)
    for tag in refs:
        for i, r in pickle.load(open(os.path.join(WORK, f'fp_{tag}.pkl'), 'rb')).items():
            for h, t in r.tolist():
                index[h].append((f'{tag}/{i}', t))
    found = []
    for i, r in pickle.load(open(os.path.join(WORK, f'fp_{q}.pkl'), 'rb')).items():
        votes = collections.Counter()
        for h, t in r.tolist():
            hits = index.get(h)
            if hits and len(hits) < 100:
                for who, tr in hits:
                    votes[who, (tr - t) // 4] += 1
        if votes:
            (who, _), n = votes.most_common(1)[0]
            found.append((n / max(1, len(r)), n, f'{q}/{i}', who))
    found.sort(reverse=True)
    with open(os.path.join(WORK, f'overlap_{q}.tsv'), 'w') as f:
        for share, n, a, b in found:
            if n >= 25:
                f.write(f'{a}\t{b}\t{n}\t{share:.3f}\n')
    hist = collections.Counter(min(n // 10 * 10, 200) for _, n, _, _ in found)
    print('votes histogram', sorted(hist.items()))
    print(sum(n >= 25 for _, n, _, _ in found), 'matches with >= 25 aligned hashes; top:', found[:5])


if __name__ == '__main__':
    if sys.argv[1] == 'build':
        build(sys.argv[2], sys.argv[3])
    else:
        match(sys.argv[2], sys.argv[3:])
