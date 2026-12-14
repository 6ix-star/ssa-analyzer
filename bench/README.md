# Tempo and key benchmark

Reproduces the comparison in the main README. Everything was tuned on **dev** only;
**key**, **tempo** and **hiphop** were never looked at while tuning.

## 1. Build the runner

```sh
cmake -S .. -B ../build -DSIXSTARAUDIO_BUILD_BENCH=ON
cmake --build ../build --target tempokey-bench
```

## 2. Get the datasets

Put them under one folder and point `MIR_DATASETS` at it:

```
$MIR_DATASETS/
  gs-mtg-key/   audio/*.LOFI.mp3, annotations/annotations.txt, annotations/beatport_metadata.txt
  gs-key/       audio/*.mp3, annotations/key/*.LOFI.key
  gs-tempo/     audio/*.mp3, annotations/tempo/*.LOFI.bpm, annotations_v2/tempo/*.LOFI.bpm
  gtzan/        hiphop/hiphop.000NN.wav
  gtzan-key/    hiphop/hiphop.000NN.lerch.txt
  gtzan-tempo/  gtzan_hiphop_000NN.bpm
```

| set | source |
|---|---|
| GiantSteps MTG Key (dev) | [GiantSteps/giantsteps-mtg-key-dataset](https://github.com/GiantSteps/giantsteps-mtg-key-dataset) |
| GiantSteps Key | audio: [Zenodo 1095691](https://zenodo.org/records/1095691), labels: [GiantSteps/giantsteps-key-dataset](https://github.com/GiantSteps/giantsteps-key-dataset) |
| GiantSteps Tempo | [GiantSteps/giantsteps-tempo-dataset](https://github.com/GiantSteps/giantsteps-tempo-dataset) (`audio_dl.sh`); v2 labels from [Schreiber & Müller](https://github.com/GiantSteps/giantsteps-tempo-dataset/tree/master/annotations_v2) |
| GTZAN hip-hop | audio: [marsyas/gtzan](https://huggingface.co/datasets/marsyas/gtzan), keys: [alexanderlerch/gtzan_key](https://github.com/alexanderlerch/gtzan_key), tempo: [TempoBeatDownbeat/gtzan_tempo_beat](https://github.com/TempoBeatDownbeat/gtzan_tempo_beat) |

## 3. Run

```sh
export MIR_DATASETS=/data/mir
python eval.py cache              # decode everything once (needs ffmpeg)
python eval.py compare key        # ours vs Essentia, with McNemar's test
python eval.py compare tempo
python eval.py compare tempo1
python eval.py compare hiphop
```

Essentia runs from its Python package (`pip install essentia`, Linux and macOS):
`RhythmExtractor2013` with the default `multifeature` method and `KeyExtractor` with
the `braw` profile, which scored best of Essentia's profiles on beats.

## Retraining the key weights

```sh
python train.py                   # 5-fold CV on dev, then writes $MIR_DATASETS/cache/weights.txt
python eval.py ours key weights=$MIR_DATASETS/cache/weights.txt
```
