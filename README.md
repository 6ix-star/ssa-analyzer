# ssa-analyzer

**Tempo, key, loudness and spectral analysis for music, in dependency-free C++17.**
MIT-licensed, compiles to native code and to a 680 KB WebAssembly module (most of it the key network's weights).

[![CI](https://github.com/6ix-star/ssa-analyzer/actions/workflows/ci.yml/badge.svg)](https://github.com/6ix-star/ssa-analyzer/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-7c9cff.svg)](LICENSE)
[![Demo](https://img.shields.io/badge/demo-in%20your%20browser-7c9cff.svg)](https://6ix-star.github.io/ssa-analyzer/)

This is the engine behind the [SixStarAudio Analyzer](https://sixstaraudio.com/analyzer) and the tempo and key
detection in the [PULSTAR](https://sixstaraudio.com/pulstar) DAW. It replaced Essentia in both, and was only
allowed to once it measured better.

**[Try it in your browser →](https://6ix-star.github.io/ssa-analyzer/)** Drop a track; it is analysed
locally in WebAssembly and never uploaded.

<a href="https://6ix-star.github.io/ssa-analyzer/"><img src="docs/demo.png" width="640" alt="The web demo: waveform, tempo, loudness and the pitch-class profile of a beat"></a>

## Install

| | |
|---|---|
| JavaScript (browser, worker, Node) | `npm install ssa-analyzer` · [docs](npm/README.md) |
| Python (wheels for Windows, macOS, Linux) | `pip install ssa-analyzer` · [docs](python/README.md) |
| C++ | add this repository with CMake and link `ssa::analyzer` (see [Building](#building)) |

```js
import { analyze } from 'ssa-analyzer';
const f = await analyze(audioBuffer);          // f.bpm, f.keyName, f.lufs ...
```

```python
import ssa_analyzer
f = ssa_analyzer.analyze_file("beat.wav")       # f["bpm"], f["key_name"], f["lufs"] ...
```

## Why use it

- **More exact tempo than Essentia.** The exact BPM (within 0.5) on 50.4% of GiantSteps Tempo against 37.1%, and on
  84.7% of recent hip-hop beats against 70.6%. Both differences are significant (McNemar, p < 0.001).
- **Better key detection than Essentia.** A small convolutional network, run by plain C++ with no ML runtime:
  68.1% exact on GiantSteps Key against 60.4%, and 56.8% against 39.5% on GTZAN hip-hop (both significant).
- **Loudness that follows BS.1770-4 to the letter.** Within 0.06 LU of FFmpeg's `ebur128` reference on every track
  tested; Essentia was off by up to 0.83 LU.
- **Faster than the Essentia pipeline it replaced:** 3.5× with the key network, and the December 2026 speed-up
  (a real-input SIMD FFT, vectorised convolutions) more than halved the time again: 5.1 → 2.35 s of CPU for a
  three-minute track, with tempo and key unchanged on all 2,785 benchmark tracks.
- **Measured against the others, not only Essentia:** on key it matches madmom's CNN and beats Essentia's EDM
  profiles and libKeyFinder; on hip-hop tempo it is the most exact of all six (see below).
- **MIT, not AGPL.** Ship it inside closed-source apps, plugins and servers.
- **No dependencies.** Six source files with their own FFT, resampler and network; the native and WebAssembly builds agree.

## Benchmarks

<img src="docs/benchmark.svg" alt="Tempo and key accuracy against Essentia">

Every parameter was tuned and the key network trained on one set (GiantSteps MTG Key); every number below comes
from sets the tuning and the training never saw.
Essentia ran as `RhythmExtractor2013` (multifeature) and `KeyExtractor` with the `braw` profile, which scored best of
its profiles on beats.

| set | metric | sixstaraudio | Essentia | right only in ours / only in Essentia |
|---|---|---|---|---|
| GiantSteps Tempo, 660 EDM tracks | Accuracy1 / Accuracy2 | **67.1% / 86.5%** | 59.8% / 82.9% | 85 / 37, p < 0.0001 |
| GiantSteps Tempo, Beatport labels | within 0.5 BPM | **50.4%** | 37.1% | 105 / 17, p < 0.0001 |
| GiantSteps Key, 599 EDM tracks | exact / MIREX | **68.1% / 74.7** | 60.4% / 68.5 | 67 / 21, p < 0.0001 |
| GTZAN hip-hop, 100 excerpts | key / Accuracy1 / within 0.5 BPM | **56.8% / 96% / 81%** | 39.5% / 95% / 75% | key: 21 / 7, p = 0.013 |
| Hip-hop beats 2025–26, 85 tracks* | Accuracy1 / within 0.5 BPM | **85.9% / 84.7%** | 77.6% / 70.6% | within 0.5: 12 / 0, p = 0.0005 |

\* From 69 producers on YouTube, BPM and key as the producers labelled them. Not redistributable, so not in the
reproducible set; the audio is no longer kept, so the key network was not measured on it.

Tempo and key are both clear wins now. Before the key network (December 2026) key was a statistical tie: the
profile detector scored 61.8% / 70.0 on GiantSteps Key and 42% on GTZAN hip-hop; the network beats it on both
(68 / 30 tracks, p = 0.0002, and 16 / 4, p = 0.012). The network is the recipe of Korzeniowski & Widmer
(EUSIPCO 2017), trained on the same set they used; larger networks trained on more data report a few points more.
[`bench/`](bench) has everything needed to
re-run the comparison.

### Against other analyzers

The same sets and scoring, other tools run in Docker ([`bench/others`](bench/others)). "Ours / theirs" counts
tracks only one of the two got right (McNemar's exact test).

<img src="docs/others.svg" alt="Key and tempo accuracy of ssa-analyzer, madmom, Essentia, libKeyFinder, beat_this and DeepRhythm">

**Key, exact** — GiantSteps Key (599) and GTZAN hip-hop (81):

| tool | GiantSteps | ours / theirs | GTZAN hip-hop | ours / theirs |
|---|---|---|---|---|
| **ssa-analyzer** | **68.1%** | | **56.8%** | |
| madmom key CNN (CC BY-NC-SA weights) | 67.8% | 38 / 36, p = 0.91 | 55.6% | 10 / 9, p = 1 |
| Essentia `KeyExtractor`, `edmm` profile | 64.9% | 65 / 46, p = 0.087 | 44.4% | 15 / 5, p = 0.041 |
| Essentia `KeyExtractor`, default `bgate` | 61.3% | 67 / 26, p < 0.0001 | 35.8% | 24 / 7, p = 0.003 |
| libKeyFinder (Mixxx) | 60.6% | 79 / 34, p < 0.0001 | 29.6% | 25 / 3, p < 0.0001 |

**Tempo** — GiantSteps Tempo (661, crowd-tapped v2 labels for Accuracy1) and GTZAN hip-hop (100):

| tool | GiantSteps Acc1 | ours / theirs | GTZAN hip-hop Acc1 / within 0.5 BPM | within 0.5: ours / theirs |
|---|---|---|---|---|
| beat_this (2024, BPM from beats) | **83.5%** | 47 / 156, p < 0.0001 | 95% / 23% | 63 / 5, p < 0.0001 |
| DeepRhythm | 71.3% | 14 / 42, p = 0.0002 | 97% / 42% | 42 / 3, p < 0.0001 |
| **ssa-analyzer** | 67.0% | | 96% / **81%** | |
| madmom `TempoEstimationProcessor` | 65.1% | 105 / 92, p = 0.39 | 94% / 51% | 35 / 5, p < 0.0001 |
| Essentia `RhythmExtractor2013` | 60.1% | 84 / 38, p < 0.0001 | 95% / 77% | 7 / 3, p = 0.34 |
| Essentia `PercivalBpmEstimator` | 51.1% | 131 / 26, p < 0.0001 | 96% / 72% | 14 / 5, p = 0.064 |

So: on key the network ties the best open model and its weights are MIT; on tempo the deep beat trackers pick the
metrical level of EDM better (beat_this by 16 points), while on hip-hop every tool finds the level and ours is the
one that gets the BPM exact — what a DAW needs when it sets its tempo from the answer. The published state of the
art on GiantSteps Tempo v2 is about 90% (TempoCNN, Schreiber & Müller 2018), not reproduced here because its code
and weights are AGPL / non-commercial.

### Speed

<img src="docs/speed.svg" alt="CPU time per three-minute track by stage, before and after the December 2026 speed-up">

One core of an i7-11800H, a three-minute track. The December 2026 pass changed how the numbers are computed, not
what they are: the spectrum is a real-input radix-4 SIMD FFT (115 → 15 µs per 4096-point frame, and more exact:
−145 dB against a double-precision DFT, the old FFT −100), the key network's convolutions run four channels at a
time with each sum in the same order, and onset detection lost its `atan2`/`cos`. Tempo and key came out identical
on all 2,785 benchmark tracks; the calibration suite (`ctest`) passes unchanged.

### Loudness and the other descriptors

<img src="docs/loudness.svg" alt="Loudness error against FFmpeg ebur128">

On 50 tracks (beats, samples, dry vocals) every other measurement agrees with Essentia's, except where Essentia is
wrong: its K-weighting filter at 44.1 kHz under-reads bass (−24.99 dB at 100 Hz instead of the −24.82 the published
coefficients give), and this is where its LUFS goes astray.

| measurement | median deviation from Essentia | correlation |
|---|---|---|
| dynamic complexity | 0.04% | 1.000 |
| spectral centroid / rolloff / zero-crossing rate | 0.08% / 0.01% / 0.00% | 1.000 |
| spectral flux / contrast | 0.11% / 0.70% | 1.000 / 0.999 |
| attack density | 0.41% | 0.996 |
| true peak | 0.007 dB | 1.000 |

The calibration suite checks each measurement against answers known in advance: the EBU Tech 3341 and 3342 test
cases, a sine sampled between its crests for true peak, 37 semitones each landing in its own pitch class, click
tracks at known rates, drum loops at known tempos, chord progressions in known keys.

## What it measures

| field | what it is |
|---|---|
| `bpm`, `bpmConfidence` | tempo, and how far it stands above its own half and double (0.5 coin toss … 1 certain) |
| `key`, `scale`, `keyStrength` | one of 24 keys and its probability among them |
| `tuningCents` | the reference pitch, measured from the music rather than assumed to be A440 |
| `integratedLufs` | ITU-R BS.1770-4 integrated loudness with both gates |
| `loudnessRange` | EBU Tech 3342 loudness range, 3 s blocks at 10 Hz |
| `truePeakDb` | BS.1770-4 Annex 2 true peak, 4× oversampled |
| `samplePeakDb`, `rmsDb`, `crestFactor` | sample-level statistics |
| `centroidHz`, `rolloffHz` | spectral balance; rolloff is where 85% of the energy lies below |
| `contrastDb`, `spectralFlux` | spectral contrast (Jiang et al. 2002), spectral flux (Peeters 2004) |
| `chroma[12]`, `tonalClarity` | harmonic pitch-class profile (Gómez 2006) and how diatonic it is |
| `attackDensity` | onsets per second (Bello et al. 2005, peak picking after Brossier 2006) |
| `dynamicComplexity` | level variation in dB (Streich 2007) |
| `zeroCrossingRate` | sign changes per sample |

## Usage

```cpp
#include <ssa/analyzer.h>

ssa::Features f = ssa::analyze(left, right, frames, 44100.f);   // right may be nullptr
std::printf("%.1f BPM, %s %s, %.1f LUFS\n", f.bpm, ssa::keyName(f.key),
            f.scale ? "minor" : "major", f.integratedLufs);
```

Each measurement is also available on its own (`detectTempo`, `detectKey`, `integratedLoudness`, `loudnessRange`,
`truePeak`, `spectralShape`, …), see [`include/ssa/analyzer.h`](include/ssa/analyzer.h).

From the command line:

```console
$ ssa-analyze beat.wav
beat.wav  (14.8 s)

  tempo            130.01 BPM   confidence 0.52
  key              A minor   strength 0.53, tuning +0 cents
  loudness         -15.0 LUFS   range 2.1 LU
  peak             -3.00 dBTP   sample -3.00 dBFS, RMS -14.8 dBFS, crest 3.89
  ...
$ ssa-analyze --json beat.wav
```

In CMake:

```cmake
include(FetchContent)
FetchContent_Declare(ssa_analyzer GIT_REPOSITORY https://github.com/6ix-star/ssa-analyzer.git GIT_TAG main)
FetchContent_MakeAvailable(ssa_analyzer)
target_link_libraries(your_app PRIVATE ssa::analyzer)
```

## How it works

**Tempo.** Spectral flux in 24 log-spaced bands, each band log-compressed first so a hi-hat's rise counts next to a
kick's. The autocorrelation of that onset signal is read at each candidate period's first eight multiples, so a
period is scored by the whole pulse train rather than one lag (Percival & Tzanetakis 2014). A log-normal prior
around 120 BPM settles the metrical level (Ellis 2007), and the winner is refined against its far multiples, where
one frame of error is an eighth of a frame in the period.

**Key.** Spectral peaks at 11 kHz give the tuning, taken as their circular mean. A log-frequency spectrogram,
24 bands an octave (two a semitone) from C2 to C7, centred on that tuning, five frames a second, goes
through five 5×5 convolutions with 16 channels, a 64-unit layer per frame and 24 scores averaged over the track
(Korzeniowski & Widmer 2017). It was trained on GiantSteps MTG Key with every track transposed ±4 semitones, plus 600 synthesised diatonic
progressions in known keys ([`bench/synth_keys.py`](bench/synth_keys.py)): on EDM previews alone it sometimes named
the dominant or the parallel mode of a plain cadence. The progressions cost nothing on real music and took a probe of
147 synthesised progressions from 100 right to 131 (the profile detector: 106). See
[`bench/train_keynet.py`](bench/train_keynet.py); the weights live in a generated header and run on plain loops,
about 0.4 s for a two-minute track. The pitch-class profile drawn in the demo is still computed the classic way:
every peak also votes for the fundamentals it could be a harmonic of. Set `TempoKeyParams::keyNet = false` for the
earlier profile scores ([`bench/train.py`](bench/train.py)).

**Loudness.** K-weighting derived for the actual sample rate from its analog prototypes (the coefficients printed
in BS.1770 are the 48 kHz case only), 400 ms blocks at 75% overlap, the −70 LUFS absolute and −10 LU relative gates.
The loudness range uses the −20 LU relative gate Tech 3342 asks for.

## Building

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The web demo: `sh web/build.sh` with [Emscripten](https://emscripten.org) on the path, then serve `web/`.

## License

MIT © 2026 Timur Maisuradze, SIA SixStarAudio. See [LICENSE](LICENSE). The demo's fonts, Orbitron and Geist, are
under the SIL Open Font License (`web/fonts`). Built by [SixStarAudio](https://sixstaraudio.com) — the home of the [PULSTAR](https://sixstaraudio.com/pulstar)
DAW, [free VST3 plugins](https://sixstaraudio.com/free-vst-plugins) and [free online audio tools](https://sixstaraudio.com/tools).
