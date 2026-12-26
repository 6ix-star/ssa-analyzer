"""python export_tempo.py model.pt -> src/temponet_weights.h (batch norm folded into the 1x1 convolutions)"""
import os, sys, torch
from common import WORK, REPO
import tempo_net as tn

ck = torch.load(sys.argv[1], map_location='cpu')
cfg = ck['cfg']
net = tn.TempoNet(int(cfg['ch']), int(cfg['hid']), int(cfg['depth']))
net.load_state_dict(ck['state']); net.eval()
ch, hid, depth = int(cfg['ch']), int(cfg['hid']), int(cfg['depth'])


def arr(name, t):
    v = t.detach().numpy().ravel()
    return f'inline const float {name}[{len(v)}] = {{\n' + ',\n'.join(
        ' ' + ','.join(f'{x:.6g}f' for x in v[i:i + 12]) for i in range(0, len(v), 12)) + '\n};\n'


def fused(conv, norm):
    g = norm.weight / torch.sqrt(norm.running_var + norm.eps)
    return conv.weight * g[:, None, None], (conv.bias - norm.running_mean) * g + norm.bias


f = net.front
body = ''
for name, (w, b) in (('kT1', fused(f[0], f[1])), ('kT2', (f[3].weight, f[3].bias)), ('kT3', fused(f[4], f[5])),
                     ('kT4', (f[7].weight, f[7].bias)), ('kT5', (f[8].weight, f[8].bias))):
    body += arr(name + 'W', w) + arr(name + 'B', b)
convs = [m for m in net.head if isinstance(m, torch.nn.Conv1d)]
body += arr('kHInW', convs[0].weight) + arr('kHInB', convs[0].bias)
for i, c in enumerate(convs[1:-1]):
    body += arr(f'kH{i}W', c.weight) + arr(f'kH{i}B', c.bias)
body += f'inline const float* const kHW[{depth}] = {{ ' + ', '.join(f'kH{i}W' for i in range(depth)) + ' };\n'
body += f'inline const float* const kHB[{depth}] = {{ ' + ', '.join(f'kH{i}B' for i in range(depth)) + ' };\n'
body += arr('kHOutW', convs[-1].weight) + arr('kHOutB', convs[-1].bias)
with open(os.path.join(REPO, 'src', 'temponet_weights.h'), 'w', encoding='utf-8', newline='\n') as o:
    o.write('// Copyright (c) 2026 SIA SixStarAudio\n// SPDX-License-Identifier: MIT\n'
            f'// Written by bench/train_temponet.py from {os.path.basename(sys.argv[1])}.\n#pragma once\nnamespace ssa {{\n'
            f'constexpr int kTempoCh = {ch}, kTempoHid = {hid}, kTempoDepth = {depth};\n' + body + '}\n')
print('params', sum(p.numel() for p in net.parameters()))
