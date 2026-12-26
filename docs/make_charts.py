# Copyright (c) 2026 SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Draws docs/tempo.svg, benchmark.svg, loudness.svg, others.svg, ranges.svg and speed.svg from docs/results.json."""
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


def others(o, path):
    """Four panels, every tool on the same sets; ssa-analyzer in colour."""
    panels = [('key_giantsteps_exact', 'Key · GiantSteps (599)'), ('key_gtzan_hiphop_exact', 'Key · GTZAN hip-hop (81)'),
              ('tempo_giantsteps_acc1', 'Tempo Accuracy1 · GiantSteps (661)'),
              ('tempo_gtzan_hiphop_within_0_5', 'Exact BPM (±0.5) · GTZAN hip-hop (100)')]
    fig, axs = plt.subplots(2, 2, figsize=(11, 6.4), dpi=100)
    fig.patch.set_facecolor(BG)
    for ax, (k, title) in zip(axs.flat, panels):
        style(ax, fig)
        items = sorted(o[k].items(), key=lambda kv: kv[1])
        ys = range(len(items))
        ax.barh(ys, [v for _, v in items], 0.62, color=[OURS if n == 'ssa-analyzer' else THEIRS for n, _ in items])
        for y, (n, v) in zip(ys, items):
            ax.text(v, y, f'  {v:g}%', va='center', fontsize=9.5, color=INK if n == 'ssa-analyzer' else MUTED,
                    fontweight='bold' if n == 'ssa-analyzer' else 'normal')
        ax.set_yticks(list(ys))
        ax.set_yticklabels([n for n, _ in items], fontsize=9.5)
        for t in ax.get_yticklabels():
            if t.get_text() == 'ssa-analyzer':
                t.set_color(OURS); t.set_fontweight('bold')
        ax.set_xlim(0, 100)
        ax.set_title(title, loc='left', fontsize=11, fontweight='bold', color=INK, pad=8)
    fig.suptitle('Against other analyzers, on the same data (higher is better)', x=0.01, ha='left', fontsize=13,
                 fontweight='bold', color=INK)
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.savefig(path, facecolor=BG)
    plt.close(fig)


def tempo(o, path):
    """The headline: which tool names the tempo a listener taps."""
    items = sorted(o['tempo_giantsteps_acc1'].items(), key=lambda kv: kv[1])
    fig, ax = plt.subplots(figsize=(9, 0.5 * len(items) + 1.2), dpi=100)
    style(ax, fig)
    mine = [n == 'ssa-analyzer' for n, _ in items]
    ax.barh(range(len(items)), [v for _, v in items], 0.64, color=[OURS if m else THEIRS for m in mine])
    for y, ((n, v), m) in enumerate(zip(items, mine)):
        ax.text(v, y, f'  {v:g}%', va='center', fontsize=12 if m else 10.5, color=INK if m else MUTED, fontweight='bold' if m else 'normal')
    ax.set_yticks(range(len(items)))
    ax.set_yticklabels([n for n, _ in items], fontsize=11)
    for t, m in zip(ax.get_yticklabels(), mine):
        if m:
            t.set_color(OURS); t.set_fontweight('bold')
    ax.set_xlim(0, 100)
    ax.set_title('Names the right tempo · GiantSteps Tempo v2, 661 tracks (Accuracy1)', loc='left', fontsize=13, fontweight='bold', color=INK, pad=12)
    fig.tight_layout()
    fig.savefig(path, facecolor=BG)
    plt.close(fig)


def ranges(t, path):
    """Where the tempo network helped and where it hurt."""
    rows = t['rows']
    fig, ax = plt.subplots(figsize=(9, 3.4), dpi=100)
    style(ax, fig)
    ax.grid(False)
    ax.grid(axis='y', color=GRID, linewidth=0.8)
    w = 0.36
    for i, (_, _, before, after) in enumerate(rows):
        ax.bar(i - w / 2, before, w, color=THEIRS)
        ax.bar(i + w / 2, after, w, color=OURS)
        ax.text(i - w / 2, before + 1.5, f'{before}', ha='center', fontsize=10, color=MUTED)
        ax.text(i + w / 2, after + 1.5, f'{after}', ha='center', fontsize=10, color=INK, fontweight='bold')
    ax.set_xticks(range(len(rows)))
    ax.set_xticklabels([f'{r[0]} BPM\n{r[1]} tracks' for r in rows], fontsize=10)
    ax.set_ylim(0, 112)
    ax.set_yticks([0, 50, 100])
    ax.tick_params(axis='y', colors=MUTED)
    ax.set_title('Accuracy1 by tempo, before and after the tempo network (%)', loc='left', fontsize=13, fontweight='bold', color=INK, pad=26)
    ax.text(0, 1.04, '■ before', transform=ax.transAxes, color=MUTED, fontsize=10)
    ax.text(0.12, 1.04, '■ now', transform=ax.transAxes, color=OURS, fontsize=10)
    fig.tight_layout()
    fig.savefig(path, facecolor=BG)
    plt.close(fig)


def speed(sp, path):
    """Milliseconds per stage for a three-minute track, before and after the December 2026 speed-up."""
    fig, ax = plt.subplots(figsize=(9, 2.6), dpi=100)
    style(ax, fig)
    shades = ['#5b6272', '#7c9cff', '#a855f7', '#00d4ff', '#4a5163', '#3b4252', '#ff4fc0', '#2b303b']
    for y, key in ((1, 'before'), (0, 'after')):
        left = 0
        for name, ms, c in zip(sp['stages'], sp[key], shades):
            ax.barh(y, ms, 0.56, left=left, color=c, edgecolor=BG, linewidth=1)
            if ms > 300:
                ax.text(left + ms / 2, y, name, ha='center', va='center', fontsize=8.5, color='#0b0d12')
            left += ms
        ax.text(left, y, f'  {left / 1000:.2f} s', va='center', fontsize=10, color=INK, fontweight='bold')
    ax.set_yticks([0, 1])
    ax.set_yticklabels(['now', 'before'], fontsize=10.5)
    ax.set_xlim(0, sum(sp['before']) * 1.15)
    ax.set_title('CPU time per three-minute track, by stage (lower is better)', loc='left', fontsize=13,
                 fontweight='bold', color=INK, pad=12)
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
        ('GTZAN hip-hop · exact BPM', 'GTZAN hip-hop', 'within 0.5 BPM'),
        ('GiantSteps Key · exact key', 'GiantSteps Key', 'exact key'),
        ('GiantSteps Key · MIREX score', 'GiantSteps Key', 'MIREX score'),
        ('GTZAN hip-hop · exact key', 'GTZAN hip-hop', 'exact key'),
    ]
    bars([(label, pick[(s, m)]['ours'], pick[(s, m)]['essentia']) for label, s, m in rows],
         'Against Essentia, on tracks never used for tuning', '%', os.path.join(HERE, 'benchmark.svg'), xmax=112)

    l = r['loudness_vs_ffmpeg_ebur128']
    bars([('Integrated LUFS · median error', l['lufs_median_error']['ours'], l['lufs_median_error']['essentia']),
          ('Integrated LUFS · worst error', l['lufs_max_error']['ours'], l['lufs_max_error']['essentia']),
          ('Loudness range · median error', l['lra_median_error']['ours'], l['lra_median_error']['essentia']),
          ('Loudness range · worst error', l['lra_max_error']['ours'], l['lra_max_error']['essentia'])],
         'Loudness error against FFmpeg ebur128 (50 tracks)', ' LU', os.path.join(HERE, 'loudness.svg'),
         lower_is_better=True)
    tempo(r['others'], os.path.join(HERE, 'tempo.svg'))
    ranges(r['tempo_by_speed'], os.path.join(HERE, 'ranges.svg'))
    others(r['others'], os.path.join(HERE, 'others.svg'))
    speed(r['speed_3min_ms'], os.path.join(HERE, 'speed.svg'))


if __name__ == '__main__':
    main()
