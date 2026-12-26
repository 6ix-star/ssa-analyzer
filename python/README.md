# ssa-analyzer

**Tempo (BPM), key, loudness (LUFS) and spectral analysis for music.**
Dependency-free C++17 with a small Python wrapper; prebuilt wheels for Windows, macOS and Linux. MIT.

**[Try it in your browser →](https://6ix-star.github.io/ssa-analyzer/)** · [C++ library and benchmarks](https://github.com/6ix-star/ssa-analyzer)

The engine behind the [SixStarAudio Analyzer](https://sixstaraudio.com/analyzer) and the tempo and key
detection in the [PULSTAR](https://sixstaraudio.com/pulstar) DAW. Measured against Essentia on public datasets:

| | ssa-analyzer | Essentia |
|---|---|---|
| Right tempo (Accuracy1), GiantSteps Tempo | **88.8%** | 60.1% |
| Tempo within 0.5 BPM, GiantSteps Tempo | **66.1%** | 37.8% |
| Tempo within 0.5 BPM, GTZAN hip-hop | **81%** | 77% |
| Key exact, GiantSteps Key | **68.1%** | 60.4% |
| Key exact, GTZAN hip-hop | **56.8%** | 39.5% |
| Integrated loudness vs FFmpeg `ebur128` | within **0.06 LU** | up to 0.83 LU off |

Full method, significance tests and comparisons with madmom, libKeyFinder and others are in the
[repository](https://github.com/6ix-star/ssa-analyzer#benchmarks).

## Install

```sh
pip install ssa-analyzer
pip install "ssa-analyzer[formats]"   # adds soundfile, to read FLAC, MP3, OGG and more
```

## Use

```python
import ssa_analyzer

f = ssa_analyzer.analyze_file("beat.wav")
print(f["bpm"], f["key_name"], f["lufs"])     # 130.01 A minor -15.04
```

Or with samples you already have, from soundfile, librosa or anything else:

```python
import librosa
y, sr = librosa.load("beat.mp3", sr=None, mono=False)
f = ssa_analyzer.analyze(y, sr)               # (n,), (n, channels) or (channels, n)
```

The analysis releases the GIL, so tracks can be processed in parallel threads. A three-minute track
takes two to three seconds of CPU.

## What you get

| key | |
|---|---|
| `bpm`, `bpm_confidence` | tempo; confidence 0.5 = coin toss against the octave neighbours, 1 = certain |
| `key`, `scale`, `key_name`, `key_strength` | e.g. `'A'`, `'minor'`, `'A minor'`; strength = probability among all 24 keys; `None` when nothing tonal was heard |
| `tuning_cents` | reference pitch relative to A440 |
| `lufs`, `lra` | integrated loudness (ITU-R BS.1770-4) and loudness range (EBU Tech 3342) |
| `true_peak_db`, `sample_peak_db`, `rms_db`, `crest_factor` | peaks and level |
| `centroid_hz`, `rolloff_hz`, `contrast_db`, `spectral_flux` | spectral shape |
| `chroma`, `tonal_clarity` | 12-bin pitch-class profile (C first) and how diatonic it is |
| `attack_density`, `zero_crossing_rate`, `dynamic_complexity`, `duration` | rhythm and dynamics |

## License

MIT © 2026 SIA SixStarAudio
