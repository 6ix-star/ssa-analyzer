# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Other analyzers on our benchmark sets. usage: python comp.py TOOL SET [workers]
Writes $MIR_DATASETS/cache/comp/SET.TOOL.json as {id: {bpm, key: [pc, scale] | None, strength}},
the format bench/eval.py scores. Sets and labels come from bench/eval.py (mounted at /bench)."""
import json, os, subprocess, sys, time
import multiprocessing as mp
import numpy as np

sys.path.insert(0, '/bench')
import eval as ev   # noqa: E402

OUT = os.path.join(ev.ROOT, 'cache', 'comp')
_tool = None


def decode(path, sr=44100):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-nostdin', '-i', path, '-ac', '1', '-ar', str(sr), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32)


def init(tool):
    global _tool
    import torch
    torch.set_num_threads(1)
    if tool == 'madmom':
        from madmom.features.key import CNNKeyRecognitionProcessor
        from madmom.features.beats import RNNBeatProcessor
        from madmom.features.tempo import TempoEstimationProcessor
        _tool = (CNNKeyRecognitionProcessor(), RNNBeatProcessor(), TempoEstimationProcessor(fps=100))
    elif tool.startswith('ess'):
        import essentia.standard as es
        _tool = es
    elif tool == 'beatthis':
        from beat_this.inference import File2Beats
        _tool = File2Beats(checkpoint_path='final0', device='cpu', dbn=False)
    elif tool == 'deeprhythm':
        from deeprhythm import DeepRhythmPredictor
        _tool = DeepRhythmPredictor()


def run(args):
    tool, i, path = args
    t0 = time.time()
    bpm, key, strength = 0.0, None, 0.0
    try:
        if tool == 'madmom':
            from madmom.features.key import key_prediction_to_label
            keyp, beatp, tempop = _tool
            key = ev.parse_key(key_prediction_to_label(keyp(path)))
            tempi = tempop(beatp(path))
            bpm = float(tempi[0][0]) if len(tempi) else 0.0
        elif tool.startswith('ess_key_'):
            es = _tool
            audio = es.MonoLoader(filename=path, sampleRate=44100)()
            k, s, strength = es.KeyExtractor(profileType=tool[len('ess_key_'):])(audio)
            key = ev.parse_key(f'{k} {s}')
        elif tool == 'ess_rhythm':
            es = _tool
            audio = es.MonoLoader(filename=path, sampleRate=44100)()
            bpm = float(es.RhythmExtractor2013(method='multifeature')(audio)[0])
        elif tool == 'ess_percival':
            es = _tool
            audio = es.MonoLoader(filename=path, sampleRate=44100)()
            bpm = float(es.PercivalBpmEstimator()(audio))
        elif tool == 'keyfinder':
            x = decode(path)
            r = subprocess.run(['kf'], input=x.tobytes(), capture_output=True, check=True).stdout
            idx = int(r.strip())
            key = None if idx >= 24 else [(9 + idx // 2) % 12, idx % 2]
        elif tool == 'beatthis':
            beats, _ = _tool(path)
            bpm = float(60.0 / np.median(np.diff(beats))) if len(beats) > 2 else 0.0
        elif tool == 'deeprhythm':
            bpm = float(_tool.predict(path))
    except Exception as e:  # one bad file must not sink a set
        print(f'{tool} {i}: {e}', file=sys.stderr, flush=True)
    return i, {'bpm': bpm, 'key': list(key) if key else None, 'strength': float(strength), 'sec': time.time() - t0}


def main():
    tool, name = sys.argv[1], sys.argv[2]
    workers = int(sys.argv[3]) if len(sys.argv) > 3 else 6
    os.makedirs(OUT, exist_ok=True)
    its = ev.items(name)
    if os.environ.get('LIMIT'):
        its = its[:int(os.environ['LIMIT'])]
    if tool == 'deeprhythm':   # fetch the weights once, before the workers race to write the same file
        from deeprhythm.utils import get_weights
        get_weights()
    t0 = time.time()
    with mp.Pool(workers, initializer=init, initargs=(tool,)) as pool:
        res = dict(pool.map(run, [(tool, i, src) for i, src, *_ in its], chunksize=1))
    if os.environ.get('LIMIT'):
        print(res); return
    with open(os.path.join(OUT, f'{name}.{tool}.json'), 'w') as f:
        json.dump(res, f)
    print(tool, name, len(res), 'tracks', f'{time.time() - t0:.0f} s', ev.score(its, res), flush=True)


if __name__ == '__main__':
    main()
