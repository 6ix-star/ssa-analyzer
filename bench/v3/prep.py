"""Decode the extra training sets to 11025 Hz PCM and write their labels.
   $MIR_DATASETS/cache/<set>/<id>.s16 + labels.tsv: id <TAB> bpm-or-empty <TAB> key-or-empty <TAB> group"""
import os, glob, subprocess, statistics
from concurrent.futures import ThreadPoolExecutor
from common import ev, WORK
X = os.path.join(ev.ROOT, 'extra')
NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']


def decode(name, rows):
    d = os.path.join(ev.ROOT, 'cache', name)
    os.makedirs(d, exist_ok=True)

    def one(r):
        i, src, bpm, key, group = r
        dst = os.path.join(d, i + '.s16')
        if not os.path.exists(dst):
            p = subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', src, '-af', 'pan=mono|c0=0.5*c0+0.5*c1',
                                '-ar', '11025', '-f', 's16le', dst + '.part'], capture_output=True,
                               creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
            if p.returncode:
                return None
            os.replace(dst + '.part', dst)
        return f'{i}\t{bpm}\t{key}\t{group}'

    with ThreadPoolExecutor(3) as ex:
        out = [x for x in ex.map(one, rows) if x]
    open(os.path.join(d, 'labels.tsv'), 'w', encoding='utf-8').write('\n'.join(out) + '\n')
    with open(os.path.join(WORK, f'{name}.list'), 'w', encoding='utf-8') as f:
        for line in out:
            i = line.split('\t')[0]
            f.write(f'{i}\t{os.path.join(d, i + ".s16")}\n')
    print(name, len(out), 'of', len(rows))


def beats_bpm(path):
    t = [float(l.split()[0]) for l in open(path) if l.strip()]
    return round(60 / statistics.median([b - a for a, b in zip(t, t[1:])]), 2) if len(t) > 4 else ''


def ballroom():
    rows = []
    for wav in glob.glob(os.path.join(X, 'ballroom/audio/BallroomData/**/*.wav'), recursive=True):
        i = os.path.splitext(os.path.basename(wav))[0]
        a = os.path.join(X, 'ballroom/ann', i + '.beats')
        if os.path.exists(a):
            rows.append((i, wav, beats_bpm(a), '', os.path.basename(os.path.dirname(wav))))
    decode('ball', rows)


def gtzan():
    rows = []
    for wav in glob.glob(os.path.join(X, 'gtzan-all/audio/genres/*/*.wav')):
        g, n = os.path.basename(wav)[:-4].split('.')
        if g == 'hiphop':          # hip-hop is a test set
            continue
        t = os.path.join(X, f'gtzan-all/tempo_beat/tempo/gtzan_{g}_{n}.bpm')
        k = os.path.join(X, f'gtzan-all/key/gtzan_key/genres/{g}/{g}.{n}.lerch.txt')
        bpm = float(open(t).read().split()[0]) if os.path.exists(t) else ''
        key = ''
        if os.path.exists(k):
            v = int(open(k).read())
            if v >= 0:
                key = f'{NAMES[(v % 12 + 9) % 12]} {"minor" if v // 12 else "major"}'
        rows.append((f'{g}{n}', wav, bpm, key, g))
    decode('gtz', rows)


if __name__ == '__main__':
    ballroom()
    gtzan()
