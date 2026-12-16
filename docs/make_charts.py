# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Draws docs/benchmark.svg and docs/loudness.svg from docs/results.json."""
import json
import os

import matplotlib

matplotlib.use('Agg')
import matplotlib.pyplot as plt

HERE = os.path.dirname(os.path.abspath(__file__))
BG, INK, MUTED, GRID = '#0f1218', '#e8ebf1', '#8d96a8', '#232836'
OURS, THEIRS = '#7c9cff', '#4a5163'

plt.rcParams.update({
    'font.family': 'sans-serif',
    'font.sans-serif': ['Inter', 'Segoe UI', 'Helvetica', 'Arial', 'DejaVu Sans'],
    'svg.fonttype': 'none',
    'text.color': INK, 'axes.labelcolor': MUTED, 'xtick.color': MUTED, 'ytick.color': INK,
})


def style(ax, fig):
    fig.patch.set_facecolor(BG)
    ax.set_facecolor(BG)
    for s in ax.spines.values():
        s.set_visible(False)
    ax.tick_params(length=0)
    ax.grid(axis='x', color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)


def bars(rows, title, unit, path, lower_is_better=False, xmax=None):
    fig, ax = plt.subplots(figsize=(9, 0.62 * len(rows) + 1.3), dpi=100)
    style(ax, fig)
    h = 0.36
    for i, (label, ours, theirs) in enumerate(rows):
        y = len(rows) - 1 - i
        ax.barh(y + h / 2, ours, h, color=OURS)
        ax.barh(y - h / 2, theirs, h, color=THEIRS)
        ax.text(ours, y + h / 2, f'  {ours:g}{unit}', va='center', fontsize=10, color=INK, fontweight='bold')
        ax.text(theirs, y - h / 2, f'  {theirs:g}{unit}', va='center', fontsize=10, color=MUTED)
    ax.set_yticks(range(len(rows)))
    ax.set_yticklabels([r[0] for r in reversed(rows)], fontsize=10.5)
    ax.set_xlim(0, xmax or max(max(r[1], r[2]) for r in rows) * 1.18)
    ax.set_title(title, loc='left', fontsize=13, fontweight='bold', color=INK, pad=26)
    note = 'lower is better' if lower_is_better else 'higher is better'
    ax.text(0, 1.02, f'■ ssa-analyzer   ', transform=ax.transAxes, color=OURS, fontsize=10)
    ax.text(0.27, 1.02, f'■ Essentia   ', transform=ax.transAxes, color=MUTED, fontsize=10)
    ax.text(1, 1.02, note, transform=ax.transAxes, color=MUTED, fontsize=9, ha='right')
    fig.tight_layout()
    fig.savefig(path, facecolor=BG)
    plt.close(fig)


def main():
    with open(os.path.join(HERE, 'results.json'), encoding='utf-8') as f:
        r = json.load(f)
    pick = {(x['set'], x['metric']): x for x in r['tempo_key']}
    rows = [
        ('GiantSteps Tempo · exact BPM (±0.5)', 'GiantSteps Tempo v1', 'within 0.5 BPM'),
        ('GiantSteps Tempo · Accuracy1', 'GiantSteps Tempo v2', 'Accuracy1'),
        ('GiantSteps Tempo · Accuracy2', 'GiantSteps Tempo v2', 'Accuracy2'),
        ('Hip-hop beats 2025-26 · exact BPM', 'Beats 2025-26 (private)', 'within 0.5 BPM'),
        ('GTZAN hip-hop · exact BPM', 'GTZAN hip-hop', 'within 0.5 BPM'),
        ('GiantSteps Key · exact key', 'GiantSteps Key', 'exact key'),
        ('GiantSteps Key · MIREX score', 'GiantSteps Key', 'MIREX score'),
        ('GTZAN hip-hop · exact key', 'GTZAN hip-hop', 'exact key'),
    ]
    bars([(label, pick[(s, m)]['ours'], pick[(s, m)]['essentia']) for label, s, m in rows],
         'Tempo and key accuracy, on data never used for tuning', '%', os.path.join(HERE, 'benchmark.svg'), xmax=112)

    l = r['loudness_vs_ffmpeg_ebur128']
    bars([('Integrated LUFS · median error', l['lufs_median_error']['ours'], l['lufs_median_error']['essentia']),
          ('Integrated LUFS · worst error', l['lufs_max_error']['ours'], l['lufs_max_error']['essentia']),
          ('Loudness range · median error', l['lra_median_error']['ours'], l['lra_median_error']['essentia']),
          ('Loudness range · worst error', l['lra_max_error']['ours'], l['lra_max_error']['essentia'])],
         'Loudness error against FFmpeg ebur128 (50 tracks)', ' LU', os.path.join(HERE, 'loudness.svg'),
         lower_is_better=True)


if __name__ == '__main__':
    main()
