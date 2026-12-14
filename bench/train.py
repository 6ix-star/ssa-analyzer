# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Train the key weights discriminatively on the dev set.

A mean key profile is the average of the right answers; this instead learns weights
that make the right key outscore the other 23. Each track offers 24 candidates — its
chroma rotated to that candidate's tonic, centred and scaled to unit length, treble
and bass apart — scored as w_mode . features + b_mode. Softmax over the 24,
cross-entropy, L2, full-batch Adam. The result is the 48 weights and the minor bias
that `TempoKeyParams` takes and `kTrainedWeights` in src/tempokey.cpp holds.

  python train.py [name=value ...]      5-fold CV on dev, then fit on all of it and save
"""
import os
import sys

import numpy as np

import eval as ev

MODE = np.array([0] * 12 + [1] * 12)


def features(chroma):
    """[24 candidates, 24 features] from one track's treble + bass chroma."""
    t, b = np.array(chroma[:12]), np.array(chroma[12:])
    out = np.zeros((24, 24))
    for m in (0, 1):
        for k in range(12):
            idx = [(k + i) % 12 for i in range(12)]
            for j, v in enumerate((t[idx], b[idx])):
                v = v - v.mean()
                n = np.linalg.norm(v)
                out[12 * m + k, 12 * j:12 * j + 12] = v / n if n > 0 else v
    return out


def train(X, y, l2=1e-3, steps=600, lr=0.05):
    W = np.zeros((2, 24))
    W[:, 0], W[:, 12] = 1.0, 0.5          # start from "the tonic is the strongest class"
    bias = np.zeros(2)
    mW, vW, mb, vb = np.zeros_like(W), np.zeros_like(W), np.zeros(2), np.zeros(2)
    for step in range(1, steps + 1):
        s = np.einsum('ncf,cf->nc', X, W[MODE]) + bias[MODE]
        s -= s.max(1, keepdims=True)
        p = np.exp(s)
        p /= p.sum(1, keepdims=True)
        p[np.arange(len(y)), y] -= 1
        p /= len(y)
        gW, gb = np.zeros_like(W), np.zeros(2)
        for m in (0, 1):
            sel = MODE == m
            gW[m] = np.einsum('nc,ncf->f', p[:, sel], X[:, sel]) + l2 * W[m]
            gb[m] = p[:, sel].sum()
        gb -= gb.mean()                    # only the difference between the modes matters
        for g, mm, vv, par in ((gW, mW, vW, W), (gb, mb, vb, bias)):
            mm *= 0.9
            mm += 0.1 * g
            vv *= 0.999
            vv += 0.001 * g * g
            par -= lr * (mm / (1 - 0.9 ** step)) / (np.sqrt(vv / (1 - 0.999 ** step)) + 1e-8)
    return W, bias


def predict(X, W, bias):
    return (np.einsum('ncf,cf->nc', X, W[MODE]) + bias[MODE]).argmax(1)


def main():
    l2 = float(os.environ.get('L2', '1e-3'))
    its, res = ev.ours('dev', ['only=key', 'dump'] + sys.argv[1:])
    rows = [(res[i]['chroma'], key) for i, _, key, _ in its if key and i in res and 'chroma' in res[i]]
    X = np.stack([features(c) for c, _ in rows])
    y = np.array([12 * m + k for _, (k, m) in rows])

    folds, hits, points = 5, 0, 0.0
    for f in range(folds):
        test = np.arange(len(y)) % folds == f
        W, b = train(X[~test], y[~test], l2)
        for a, t in zip(predict(X[test], W, b), y[test]):
            hits += a == t
            points += ev.key_points((a % 12, a // 12), (t % 12, t // 12))
    print(f'cross-validated: exact {100 * hits / len(y):.1f}%, MIREX {100 * points / len(y):.1f}  (l2={l2})')

    W, b = train(X, y, l2)
    with open(ev.WEIGHTS, 'w') as fh:
        for row in (W[0, :12], W[1, :12], W[0, 12:], W[1, 12:]):
            fh.write(' '.join(f'{v:.5f}' for v in row) + '\n')
    print(f'weights -> {ev.WEIGHTS}, minorBias {b[1] - b[0]:.5f}')


if __name__ == '__main__':
    main()
