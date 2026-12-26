"""Tempo network: learned onset channels, their autocorrelation read on a log-BPM grid at several
multiples of each candidate period, and convolutions along the tempo axis (so a pattern learned at
one tempo works at every tempo). ~20-30 k parameters; plain loops in C++.

  python tempo_net.py cv  [name=value ...]     5-fold CV over the labelled dev sets
  python tempo_net.py fit out.pt [...]         one model on everything
"""
import os, sys, time, json
import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
from common import *

FPS = 11025 / 512
BPM_LO, PER_OCT, BINS = 30.0, 36, 120            # 30 .. ~300 BPM
GRID = BPM_LO * 2 ** (np.arange(BINS) / PER_OCT)
MULTS = [1 / 3, 1 / 2, 2 / 3, 1, 3 / 2, 2, 3, 4]
NFFT = 4096
MAXT = 2048                                       # ~95 s
MULT_CAND = [0.5, 2 / 3, 0.75, 1, 4 / 3, 1.5, 2]
DEV = 'cuda' if torch.cuda.is_available() and os.environ.get('CPU') != '1' else 'cpu'
torch.set_num_threads(int(os.environ.get("THREADS", 3)))


class TempoNet(nn.Module):
    def __init__(self, ch=16, hid=32, depth=4):
        super().__init__()
        self.front = nn.Sequential(
            nn.Conv1d(40, 2 * ch, 1), nn.BatchNorm1d(2 * ch), nn.ELU(),
            nn.Conv1d(2 * ch, 2 * ch, 5, padding=2, groups=2 * ch), nn.Conv1d(2 * ch, ch, 1), nn.BatchNorm1d(ch), nn.ELU(),
            nn.Conv1d(ch, ch, 5, padding=2, groups=ch), nn.Conv1d(ch, ch, 1), nn.ReLU())
        lags = torch.tensor(np.outer(60 * FPS / GRID, MULTS), dtype=torch.float32)      # [BINS, M]
        self.register_buffer('lags', lags)
        self.register_buffer('pos', torch.tensor(np.log2(GRID / 120), dtype=torch.float32))
        inp = ch * len(MULTS) + 1 + 2 * ch
        layers = [nn.Conv1d(inp, hid, 1), nn.ELU()]
        for i in range(depth):
            layers += [nn.Conv1d(hid, hid, 5, padding=2 * 2 ** i, dilation=2 ** i), nn.ELU(), nn.Dropout(0.1)]
        layers += [nn.Conv1d(hid, 1, 1)]
        self.head = nn.Sequential(*layers)

    def forward(self, x, n):                      # x: [B, 40, T], n: valid frames
        B, _, T = x.shape
        mask = (torch.arange(T, device=x.device)[None] < n[:, None]).float()[:, None]
        nf = n.float()[:, None, None]
        x = (x - (x * mask).sum((1, 2), keepdim=True) / (nf * 40)) * mask
        o = self.front(x) * mask
        mean = o.sum(2, keepdim=True) / nf
        std = (((o - mean) * mask) ** 2).sum(2, keepdim=True).div(nf).add(1e-8).sqrt()
        c = (o - mean) * mask / (std + 0.1)
        f = torch.fft.rfft(c.float(), NFFT)
        ac = torch.fft.irfft(f.real ** 2 + f.imag ** 2, NFFT)
        lag = self.lags.flatten()                 # [BINS*M]
        i = lag.floor().long()
        frac = lag - i
        ok = (i[None] + 1 < n[:, None] * 3 // 4).float()
        v = ac[:, :, i] * (1 - frac) + ac[:, :, i + 1] * frac
        v = v * ok[:, None] / (n[:, None, None].float() - lag[None, None]).clamp(min=8)     # unbiased
        v = v.reshape(B, -1, BINS, len(MULTS)).permute(0, 3, 1, 2).reshape(B, -1, BINS)
        g = torch.cat([mean, std], 1).expand(-1, -1, BINS)
        h = torch.cat([v, self.pos[None, None].expand(B, -1, -1), g], 1)
        return self.head(h)[:, 0]                 # [B, BINS]


def target(bpm):
    p = np.log2(np.asarray(bpm) / BPM_LO) * PER_OCT
    t = np.exp(-0.5 * ((np.arange(BINS)[None] - p[:, None]) / 0.8) ** 2)
    return (t / t.sum(1, keepdims=True)).astype(np.float32)


def load(names):
    """[(set, id, mel [T,40] float16, bpm, group)]"""
    rows = []
    for s in names:
        for i, (b, _, g) in sorted(labels(s).items()):
            if not b or not 35 < b < 290:
                continue
            m = mel(s, i)
            if len(m) > 100:
                rows.append((s, i, m.astype(np.float16), b, g))
    return rows


def stretch(m, r):
    """Play r times faster."""
    T = max(64, int(round(len(m) / r)))
    x = np.arange(T) * r
    i = np.minimum(x.astype(int), len(m) - 2)
    f = np.clip(x - i, 0, 1)[:, None]
    return m[i] * (1 - f) + m[i + 1] * f


def batch(rows, rng, crop, aug):
    xs, ys, ns = [], [], []
    for _, _, m, bpm, _ in rows:
        r = float(2 ** rng.uniform(-aug, aug))
        if not 40 < bpm * r < 280:
            r = 1.0
        need = int(crop * r) + 2
        t0 = rng.integers(0, max(1, len(m) - need + 1))
        s = stretch(m[t0:t0 + need].astype(np.float32), r)[:crop]
        # a random spectral tilt and band mask
        s = s + rng.uniform(-.5, .5) * np.linspace(-1, 1, 40)
        if rng.random() < .5:
            a = rng.integers(0, 34); s[:, a:a + rng.integers(1, 7)] = 0
        out = np.zeros((crop, 40), np.float32); out[:len(s)] = s
        xs.append(out); ys.append(bpm * r); ns.append(len(s))
    return (torch.from_numpy(np.stack(xs)).transpose(1, 2).to(DEV), torch.from_numpy(target(ys)).to(DEV),
            torch.tensor(ns, device=DEV))


def train(rows, weights, cfg, seed=0, log=False):
    torch.manual_seed(seed)
    rng = np.random.default_rng(seed)
    net = TempoNet(int(cfg['ch']), int(cfg['hid']), int(cfg['depth'])).to(DEV)
    opt = torch.optim.AdamW(net.parameters(), lr=cfg['lr'], weight_decay=cfg['wd'])
    steps = int(cfg['steps'])
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, cfg['lr'], total_steps=steps, pct_start=0.1)
    p = np.asarray(weights, float); p /= p.sum()
    t0 = time.time()
    for k in range(steps):
        idx = rng.choice(len(rows), int(cfg['bs']), p=p)
        x, y, n = batch([rows[j] for j in idx], rng, int(cfg['crop']), cfg['aug'])
        loss = -(y * F.log_softmax(net(x, n), 1)).sum(1).mean()
        opt.zero_grad(); loss.backward(); torch.nn.utils.clip_grad_norm_(net.parameters(), 5.0); opt.step(); sched.step()
        if log and k % 250 == 0:
            print(f'  step {k} loss {loss.item():.3f} {time.time()-t0:.0f}s', flush=True)
    return net.eval()


@torch.no_grad()
def predict(net, rows):
    out = []
    for r in rows:
        m = r[2][:MAXT].astype(np.float32)
        x = torch.from_numpy(m.T[None]).to(DEV)
        out.append(F.softmax(net(x, torch.tensor([len(m)], device=DEV)), 1)[0].cpu().numpy())
    return np.array(out)


def mass(p, bpm):
    near = np.abs(np.log2(GRID / bpm)) <= 0.06
    return float(p[near].sum()) if near.any() else 0.0


def choose(p, base, stay=1.0):
    s = [mass(p, base * m) * (stay if m == 1 else 1.0) for m in MULT_CAND]
    return base * MULT_CAND[int(np.argmax(s))]


def base_of(rows):
    tabs = {}
    out = []
    for s, i, *_ in rows:
        if s not in tabs:
            tabs[s] = base_tempo('dev' if s == 'mtg' else s)
        out.append(tabs[s].get(i, 0.0))
    return out


def report(rows, probs, stays=(1.0, 1.5, 2.5)):
    base = base_of(rows)
    out = {}
    for s in sorted({r[0] for r in rows}):
        sel = [k for k, r in enumerate(rows) if r[0] == s]
        acc = lambda f: round(100 * np.mean([ratio_class(f(k), rows[k][3]) == 'x1' for k in sel]), 1)
        out[s] = {'n': len(sel), 'base': acc(lambda k: base[k]), 'net': acc(lambda k: GRID[probs[k].argmax()]),
                  **{f'choose{st}': acc(lambda k: choose(probs[k], base[k], st)) for st in stays}}
    return out


CFG = dict(ch=16, hid=32, depth=4, lr=4e-3, wd=0.05, steps=2500, bs=48, crop=512, aug=0.3, beats=0.3, fma=0.3, loops=0.08)


def weights_of(rows, cfg):
    """Human labels weigh 1 a track; synthetic and pseudo-labelled sets take a fixed share of the batches."""
    n = {}
    for r in rows:
        n[r[0]] = n.get(r[0], 0) + 1
    human = sum(v for k, v in n.items() if k not in ('beats', 'fma', 'loops'))
    share = {k: cfg.get(k, 0.3) for k in ('beats', 'fma', 'loops') if k in n}
    rest = 1 - sum(share.values())
    return [share[r[0]] / n[r[0]] if r[0] in share else rest / human for r in rows]


if __name__ == '__main__':
    cfg = dict(CFG)
    args = [a for a in sys.argv[2:] if '=' in a]
    for a in args:
        k, v = a.split('=')
        cfg[k] = v if k in ('sets',) else float(v)
    sets = cfg.get('sets', 'mtg,ball,gtz').split(',')
    rows = load(sets)
    print({s: sum(r[0] == s for r in rows) for s in sets}, cfg, DEV, flush=True)
    if sys.argv[1] == 'fit':
        net = train(rows, weights_of(rows, cfg), cfg, seed=int(cfg.get('seed', 0)), log=True)
        torch.save({'cfg': cfg, 'state': net.state_dict()}, sys.argv[2])
        sys.exit()
    print('params', sum(p.numel() for p in TempoNet(int(cfg['ch']), int(cfg['hid']), int(cfg['depth'])).parameters()))
    # folds over the human-labelled tracks; synthetic / pseudo-labelled ones only ever train
    human = [k for k, r in enumerate(rows) if r[0] not in ('beats', 'fma', 'loops')]
    order = np.random.default_rng(1234).permutation(human)
    probs = np.zeros((len(rows), BINS))
    folds = int(cfg.get('folds', 5))
    for f in range(folds):
        test = order[f::folds]
        tr = [rows[k] for k in range(len(rows)) if k not in set(test.tolist())]
        net = train(tr, weights_of(tr, cfg), cfg, seed=f)
        probs[test] = predict(net, [rows[k] for k in test])
        done = order[[j for j in range(len(order)) if j % folds <= f]]
        print(f'fold {f}', json.dumps(report([rows[k] for k in done], probs[done])), flush=True)
    np.save(os.path.join(WORK, f'cv_tempo_{cfg.get("tag", 0):.0f}.npy'), probs)
