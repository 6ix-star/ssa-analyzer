# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Train the key network on GiantSteps MTG Key (dev) and write src/keynet_weights.h.

The input is the spectrogram src/keynet.cpp computes, dumped by the bench runner, so
training and inference read the same numbers:

  python eval.py ours dev only=key spec=$MIR_DATASETS/spec/dev
  python train_keynet.py                     train, pick the epoch on a held-out part of dev
  python train_keynet.py export              write the header from the saved model

Augmentation is transposition: the crop slides 2 bands a semitone over the 136
computed, and the label moves with it. The test sets are never read here.
"""
import os
import sys

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

import eval as ev

BANDS, CROP, AT = 136, 120, 8
CH, LAYERS, HIDDEN = int(os.environ.get('CH', 8)), int(os.environ.get('LAYERS', 5)), int(os.environ.get('HIDDEN', 48))
SEED = int(os.environ.get('SEED', 0))
OUT = os.path.join(ev.ROOT or '.', 'cache', f'keynet-{CH}-{LAYERS}-{HIDDEN}-{SEED}{"-synth" if os.environ.get("SYNTH") == "1" else ""}{"-all" if os.environ.get("ALL") == "1" else ""}.pt')
HEADER = os.path.join(ev.HERE, '..', 'src', 'keynet_weights.h')


class KeyNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.convs = nn.ModuleList([nn.Conv2d(1 if i == 0 else CH, CH, 5, padding=2) for i in range(LAYERS)])
        self.norms = nn.ModuleList([nn.BatchNorm2d(CH) for _ in range(LAYERS)])
        self.dense = nn.Linear(CH * CROP, HIDDEN)
        self.out = nn.Linear(HIDDEN, 24)
        self.drop = nn.Dropout(0.3)

    def forward(self, x):                      # x: [B, T, CROP]
        x = x - x.mean(dim=(1, 2), keepdim=True)
        x = x.unsqueeze(1)
        for conv, norm in zip(self.convs, self.norms):
            x = F.elu(norm(conv(x)))
        b, c, t, f = x.shape
        x = x.permute(0, 2, 1, 3).reshape(b, t, c * f)
        x = self.out(self.drop(F.elu(self.dense(x))))
        return x.mean(1)                       # [B, 24]


def load(name):
    its = ev.items(name)
    specs, labels = [], []
    for i, _, key, _ in its:
        path = os.path.join(ev.ROOT, 'spec', name, f'{i}.f32')
        if key and os.path.exists(path):
            s = np.fromfile(path, dtype=np.float32).reshape(-1, BANDS)
            if len(s) >= 20:
                specs.append(s)
                labels.append(12 * key[1] + key[0])
    return specs, np.array(labels)


def shifted(label, s):
    """The key once the crop is moved up s semitones (the music reads s lower)."""
    return 12 * (label // 12) + (label % 12 - s) % 12


def batch(specs, labels, idx, frames, rng):
    xs, ys = [], []
    for j in idx:
        s = specs[j]
        t0 = rng.integers(0, max(1, len(s) - frames + 1))
        sh = int(rng.integers(-4, 5))
        xs.append(s[t0:t0 + frames, AT + 2 * sh:AT + 2 * sh + CROP])
        ys.append(shifted(labels[j], sh))
    n = min(len(x) for x in xs)
    return torch.from_numpy(np.stack([x[:n] for x in xs])), torch.from_numpy(np.array(ys))


def predict(model, specs):
    model.eval()
    out = []
    with torch.no_grad():
        for s in specs:
            out.append(model(torch.from_numpy(s[None, :, AT:AT + CROP])).numpy()[0])
    return np.array(out)


def scores(logits, labels):
    pred = logits.argmax(1)
    exact = float(np.mean(pred == labels))
    mirex = float(np.mean([ev.key_points((p % 12, p // 12), (t % 12, t // 12)) for p, t in zip(pred, labels)]))
    return 100 * exact, 100 * mirex


def train():
    torch.manual_seed(SEED)
    torch.set_num_threads(int(os.environ.get('THREADS', 6)))
    rng = np.random.default_rng(SEED)
    specs, labels = load('dev')
    real = len(labels)
    order = np.random.default_rng(1234).permutation(real)
    held = set(order[:len(order) * 15 // 100].tolist())          # the same held-out tracks for every run
    if os.environ.get('ALL') == '1':                              # the final fit: all of dev, the last epoch
        held = set()
    if os.environ.get('SYNTH') == '1':                            # synth_keys.py: textbook harmony
        sp, lb = load('synth')
        specs, labels = specs + sp, np.concatenate([labels, lb])
    tr = [j for j in range(len(labels)) if j not in held]
    ho = sorted(held)
    model = KeyNet()
    opt = torch.optim.Adam(model.parameters(), lr=1e-3, weight_decay=1e-4)
    epochs = int(os.environ.get('EPOCHS', 60))
    sched = torch.optim.lr_scheduler.CosineAnnealingLR(opt, epochs)
    best = (-1, 0)
    for ep in range(epochs):
        model.train()
        perm = rng.permutation(tr)
        loss_sum = 0.0
        for k in range(0, len(perm), 16):
            x, y = batch(specs, labels, perm[k:k + 16], 150, rng)
            loss = F.cross_entropy(model(x), y)
            opt.zero_grad()
            loss.backward()
            opt.step()
            loss_sum += loss.item() * len(y)
        sched.step()
        if not ho:
            print(f'epoch {ep:2d}  loss {loss_sum / len(tr):.3f}', flush=True)
            continue
        ex, mx = scores(predict(model, [specs[j] for j in ho]), labels[ho])
        mark = ''
        if ex > best[0]:
            best = (ex, ep)
            torch.save(model.state_dict(), OUT)
            mark = ' *'
        print(f'epoch {ep:2d}  loss {loss_sum / len(tr):.3f}  held-out exact {ex:.1f}  MIREX {mx:.1f}{mark}', flush=True)
    torch.save(model.state_dict(), OUT.replace('.pt', '-last.pt'))
    print(f'best held-out exact {best[0]:.1f} at epoch {best[1]} -> {OUT}')


def fused(conv, norm):
    g = norm.weight / torch.sqrt(norm.running_var + norm.eps)
    w = conv.weight * g[:, None, None, None]
    b = (conv.bias - norm.running_mean) * g + norm.bias
    return w.detach().numpy().ravel(), b.detach().numpy()


def export(path=OUT):
    model = KeyNet()
    model.load_state_dict(torch.load(path))
    model.eval()
    arr = lambda name, v: f'inline const float {name}[{len(v)}] = {{\n' + ',\n'.join(
        ' ' + ','.join(f'{x:.6g}f' for x in v[i:i + 12]) for i in range(0, len(v), 12)) + '\n};\n'
    body = ''
    for i, (c, n) in enumerate(zip(model.convs, model.norms)):
        w, b = fused(c, n)
        body += arr(f'kConv{i}W', w) + arr(f'kConv{i}B', b)
    body += f'inline const float* const kConvW[{LAYERS}] = {{ ' + ', '.join(f'kConv{i}W' for i in range(LAYERS)) + ' };\n'
    body += f'inline const float* const kConvB[{LAYERS}] = {{ ' + ', '.join(f'kConv{i}B' for i in range(LAYERS)) + ' };\n'
    body += arr('kDenseW', model.dense.weight.detach().numpy().ravel()) + arr('kDenseB', model.dense.bias.detach().numpy())
    body += arr('kOutW', model.out.weight.detach().numpy().ravel()) + arr('kOutB', model.out.bias.detach().numpy())
    with open(HEADER, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio\n// SPDX-License-Identifier: MIT\n'
                f'// Written by bench/train_keynet.py from {os.path.basename(path)}. Batch norm is folded into the convolutions.\n'
                '#pragma once\nnamespace ssa {\nconstexpr bool kKeyNetTrained = true;\n'
                f'constexpr int kKeyConvLayers = {LAYERS}, kKeyChannels = {CH}, kKeyHidden = {HIDDEN};\n'
                + body + '}\n')
    print(f'wrote {HEADER}')


if __name__ == '__main__':
    if not ev.ROOT:
        sys.exit('set MIR_DATASETS')
    export(*sys.argv[2:3]) if sys.argv[1:2] == ['export'] else train()
