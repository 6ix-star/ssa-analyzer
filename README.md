# ssa-analyzer

**Tempo, key, loudness and spectral analysis for music, in dependency-free C++17.**
It names the right tempo on 88.8% of GiantSteps, ahead of every other analyzer we ran, a 2024 transformer included.
MIT-licensed, compiles to native code and to a small WebAssembly module (most of it the two networks' weights).

[![CI](https://github.com/6ix-star/ssa-analyzer/actions/workflows/ci.yml/badge.svg)](https://github.com/6ix-star/ssa-analyzer/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-7c9cff.svg)](LICENSE)
[![Demo](https://img.shields.io/badge/demo-in%20your%20browser-7c9cff.svg)](https://6ix-star.github.io/ssa-analyzer/)

This is the engine behind the [SixStarAudio Analyzer](https://sixstaraudio.com/analyzer) and the tempo and key
detection in the [PULSTAR](https://sixstaraudio.com/pulstar) DAW. It replaced Essentia in both, and was only
allowed to once it measured better. The tempo network of 26 December 2026 is here first; the products still run the
version before it.

**[Try it in your browser →](https://6ix-star.github.io/ssa-analyzer/)** Drop a track; it is analysed
locally in WebAssembly and never uploaded.

<img src="docs/tempo.svg" alt="Tempo accuracy on GiantSteps: ssa-analyzer 88.8%, beat_this 83.5%, DeepRhythm 71.3%, madmom 65.1%, Essentia 60.1%">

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

- **The right tempo more often than anything else we measured.** 88.8% on GiantSteps Tempo against 83.5% for
  beat_this, 71.3% for DeepRhythm, 65.1% for madmom and 60.1% for Essentia, from a network of 28,000 weights
  (113 KB). All four differences are significant (McNemar, p ≤ 0.0013).
- **And the exact one.** Within 0.5 BPM on 66.1% of GiantSteps against 37.8% for Essentia, and on 81% of GTZAN
  hip-hop, where the deep beat trackers manage 23 to 51%.
- **Better key detection than Essentia.** A small convolutional network, run by plain C++ with no ML runtime:
  68.1% exact on GiantSteps Key against 60.4%, and 56.8% against 39.5% on GTZAN hip-hop (both significant).
- **Loudness that follows BS.1770-4 to the letter.** Within 0.06 LU of FFmpeg's `ebur128` reference on every track
  tested; Essentia was off by up to 0.83 LU.
- **Faster than the Essentia pipeline it replaced:** 3.5× with the key network, and the December 2026 speed-up
  (a real-input SIMD FFT, vectorised convolutions) more than halved the time again: 5.1 → 2.35 s of CPU for a
  three-minute track. The tempo network adds about 1%.
- **Measured against the others, not only Essentia:** on key it matches madmom's CNN and beats Essentia's EDM
  profiles and libKeyFinder (see below).
- **MIT, not AGPL.** Ship it inside closed-source apps, plugins and servers.
- **No dependencies.** Seven source files with their own FFT, resampler and network; the native and WebAssembly builds agree.

## Benchmarks

<img src="docs/benchmark.svg" alt="Tempo and key accuracy against Essentia">

Nothing below was tuned or trained on the tracks it is measured on. The key network saw GiantSteps MTG Key; the tempo
network saw the same audio, Ballroom, and GTZAN without its hip-hop ([`bench/v3`](bench/v3)). Training audio that
turned out to overlap a test set was found by fingerprint and removed.
Essentia ran as `RhythmExtractor2013` (multifeature) and `KeyExtractor` with the `braw` profile, which scored best of
its profiles on beats.

| set | metric | sixstaraudio | Essentia | right only in ours / only in Essentia |
|---|---|---|---|---|
| GiantSteps Tempo, 661 EDM tracks | Accuracy1 / Accuracy2 | **88.8% / 97.3%** | 60.1% / 82.9% | 208 / 18, p < 0.0001 |
| GiantSteps Tempo, Beatport labels | within 0.5 BPM | **66.1%** | 37.8% | 209 / 22, p < 0.0001 |
| GiantSteps Key, 599 EDM tracks | exact / MIREX | **68.1% / 74.7** | 60.4% / 68.5 | 67 / 21, p < 0.0001 |
| GTZAN hip-hop, 100 excerpts | key / Accuracy1 / within 0.5 BPM | **56.8% / 97% / 81%** | 39.5% / 95% / 77% | key: 21 / 7, p = 0.013 |
| Hip-hop beats 2025–26, 85 tracks* | Accuracy1 / within 0.5 BPM | **85.9% / 84.7%** | 77.6% / 70.6% | within 0.5: 12 / 0, p = 0.0005 |

\* From 69 producers on YouTube, BPM and key as the producers labelled them. Not redistributable, so not in the
reproducible set; the audio is no longer kept, so neither network was measured on it: these are the numbers of the
version before them.

### What the tempo network changed, and what it cost

<img src="docs/ranges.svg" alt="Accuracy1 by tempo range before and after the tempo network: under 90 BPM 58 to 32, 90-115 97 to 86, 115-135 89 to 93, 135-155 94 to 97, 155-180 6 to 90">

The estimator always found the pulse; it named drum & bass at half its tempo. The network only chooses among the
metrical relatives of that estimate, and it took GiantSteps from 67.0% to 88.8% (163 tracks gained, 19 lost).

**Slow electronic tracks got worse:** under 90 BPM, 32% instead of 58% now, because they are named at double time. On
GTZAN hip-hop, where 87 of the 100 tracks are under 115 BPM, there was no such loss (96% → 97%, 3 gained, 2 lost). If your music
is slow, `TempoKeyParams::tempoNet = false` gives the earlier behaviour.

### Key

Before the key network (December 2026) key was a statistical tie: the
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
| **ssa-analyzer** | **88.8%** | | **97%** / **81%** | |
| beat_this (2024, BPM from beats) | 83.5% | 74 / 39, p = 0.0013 | 95% / 23% | 63 / 5, p < 0.0001 |
| DeepRhythm | 71.3% | 159 / 43, p < 0.0001 | **97%** / 42% | 42 / 3, p < 0.0001 |
| madmom `TempoEstimationProcessor` | 65.1% | 193 / 36, p < 0.0001 | 94% / 51% | 35 / 5, p < 0.0001 |
| Essentia `RhythmExtractor2013` | 60.1% | 208 / 18, p < 0.0001 | 95% / 77% | 8 / 4, p = 0.39 |
| Essentia `PercivalBpmEstimator` | 51.1% | 283 / 34, p < 0.0001 | 96% / 72% | 14 / 5, p = 0.064 |

So: on key the network ties the best open model and its weights are MIT. On tempo it names the level a listener taps
more often than any tool here. Two honest exceptions: with octave errors forgiven (Accuracy2) DeepRhythm has 98.5% to
our 97.3%, and on hip-hop every tool finds the level, so the difference there is precision, where Essentia is close.
The published state of the art on GiantSteps Tempo v2 is about 90% (TempoCNN, Schreiber & Müller 2018), not
reproduced here because its code and weights are AGPL / non-commercial. The two label sets of GiantSteps agree with
each other on 81.7% of the tracks, so there is not much room left above.

### Speed

<img src="docs/speed.svg" alt="CPU time per three-minute track by stage, before and after the December 2026 speed-up">

One core of an i7-11800H, a three-minute track. The December 2026 pass changed how the numbers are computed, not
what they are: the spectrum is a real-input radix-4 SIMD FFT (115 → 15 µs per 4096-point frame, and more exact:
−145 dB against a double-precision DFT, the old FFT −100), the key network's convolutions run four channels at a
time with each sum in the same order, and onset detection lost its `atan2`/`cos`. Tempo and key came out identical
on all 2,785 benchmark tracks. The chart was drawn before the tempo network, which costs about 1% more.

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
around 120 BPM gives a first metrical level (Ellis 2007), and the winner is refined against its far multiples, where
one frame of error is an eighth of a frame in the period.

A network of 28,000 weights then says which level a listener would count: 40 mel bands, learned onsets, their
autocorrelation on a logarithmic tempo grid. It can only move the estimate to ½, ⅔, ¾, 4/3, 3/2 or 2 times itself, it
has to prefer the new level by half as much again, and it may double only when there are low onsets at the faster rate
(a kick with a hat between is not double time). The digits after the point always come from the estimator.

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

MIT © 2026 SIA SixStarAudio. See [LICENSE](LICENSE). The tempo network was trained with Hendrik Schreiber's tempo labels
for GiantSteps MTG Key ([Zenodo 3553592](https://zenodo.org/records/3553592), CC BY 4.0). The demo's fonts, Orbitron and Geist, are
under the SIL Open Font License (`web/fonts`). Built by [SixStarAudio](https://sixstaraudio.com) — the home of the [PULSTAR](https://sixstaraudio.com/pulstar)
DAW, [free VST3 plugins](https://sixstaraudio.com/free-vst-plugins) and [free online audio tools](https://sixstaraudio.com/tools).
