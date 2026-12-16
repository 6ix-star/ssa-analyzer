# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Synthetic progressions in known keys, mixed into the key network's training.

Trained on GiantSteps alone, the network sometimes named the dominant or the
parallel mode of a plain synthesised cadence: EDM previews teach it little about
textbook harmony. These are diatonic progressions with the tonic first and last,
in random keys, voicings, tempi and timbres, with and without drums, written as
16-bit mono PCM at 11025 Hz into $MIR_DATASETS/cache/synth with a labels.tsv.

  python synth_keys.py [count]
"""
import os
import sys

import numpy as np

import eval as ev

SR = 11025
# Scale degrees (0-based) of chord roots; the triad quality follows the mode.
MAJOR = [[0, 3, 4, 0], [0, 4, 5, 3], [0, 5, 3, 4], [0, 3, 0, 4], [0, 1, 4, 0], [0, 5, 1, 4], [0, 3, 4, 3, 0],
         [0, 4, 0, 3], [0, 2, 3, 4]]
MINOR = [[0, 3, 4, 0], [0, 5, 2, 6], [0, 3, 6, 0], [0, 6, 5, 6], [0, 5, 3, 4], [0, 3, 0, 4], [0, 1, 4, 0],
         [0, 5, 6, 0], [0, 2, 5, 4]]
SCALE = {0: [0, 2, 4, 5, 7, 9, 11], 1: [0, 2, 3, 5, 7, 8, 10]}


def triad(tonic, mode, degree, harmonic_v):
    sc = SCALE[mode]
    notes = [sc[(degree + k) % 7] + 12 * ((degree + k) // 7) for k in (0, 2, 4)]
    if mode == 1 and degree == 4 and harmonic_v:      # the raised leading tone of a minor cadence
        notes[1] += 1
    return [tonic + n for n in notes]


def tone(f, t, timbre, rng):
    if timbre == 'sine':
        return np.sin(2 * np.pi * f * t)
    h = {'soft': 3, 'saw': 10, 'square': 10}[timbre]
    out = np.zeros_like(t)
    for k in range(1, h + 1):
        if timbre == 'square' and k % 2 == 0:
            continue
        if f * k > SR / 2 - 200:
            break
        out += np.sin(2 * np.pi * f * k * t + rng.uniform(0, 6.28)) / k
    return out


def track(rng):
    tonic, mode = int(rng.integers(12)), int(rng.integers(2))
    prog = (MAJOR if mode == 0 else MINOR)[rng.integers(9)]
    bpm = rng.uniform(70, 160)
    beats_per_chord = int(rng.choice([2, 4, 4, 8]))
    reps = max(1, int(np.ceil(30 / (len(prog) * beats_per_chord * 60 / bpm))))
    seq = list(prog) * reps
    harmonic_v = rng.random() < 0.6
    timbre = rng.choice(['sine', 'soft', 'saw', 'square'])
    octave = 48 + int(rng.integers(-1, 2)) * 12
    dur = beats_per_chord * 60 / bpm
    n = int(len(seq) * dur * SR)
    x = np.zeros(n)
    for i, deg in enumerate(seq):
        a, b = int(i * dur * SR), int((i + 1) * dur * SR)
        t = np.arange(b - a) / SR
        env = np.minimum(1, t / 0.02) * np.exp(-t * rng.uniform(0, 1.5))
        notes = triad(tonic, mode, deg, harmonic_v)
        for j, m in enumerate(notes):
            x[a:b] += 0.08 * env * tone(440 * 2 ** ((octave + m - 69) / 12), t, timbre, rng)
        root = octave - 12 + notes[0] - (12 if notes[0] >= 12 else 0)
        x[a:b] += 0.12 * env * tone(440 * 2 ** ((root - 69) / 12), t, 'soft', rng)
    if rng.random() < 0.7:                            # kick and hat
        beat = 60 / bpm
        for k in range(int(n / SR / beat)):
            a = int(k * beat * SR)
            t = np.arange(min(int(0.3 * SR), n - a)) / SR
            x[a:a + len(t)] += 0.5 * np.sin(2 * np.pi * 50 * t * (1 + 2 * np.exp(-t * 30))) * np.exp(-t * 12)
            h = a + int(beat * SR / 2)
            if h + 400 < n:
                x[h:h + 400] += 0.05 * rng.standard_normal(400) * np.exp(-np.arange(400) / 80)
    x += 0.003 * rng.standard_normal(n)
    x *= 0.7 / max(1e-9, np.abs(x).max())
    return x, tonic, mode


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 600
    out = os.path.join(ev.ROOT, 'cache', 'synth')
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(2026)
    names = 'C C# D Eb E F F# G Ab A Bb B'.split()
    with open(os.path.join(out, 'labels.tsv'), 'w') as f:
        for i in range(count):
            x, tonic, mode = track(rng)
            (np.clip(x, -1, 1) * 32767).astype('<i2').tofile(os.path.join(out, f's{i:04d}.s16'))
            f.write(f's{i:04d}\t{names[tonic]} {"minor" if mode else "major"}\n')
    print(f'{count} tracks -> {out}')


if __name__ == '__main__':
    main()
