# ssa-analyzer

**Tempo (BPM), key, loudness (LUFS) and spectral analysis for music, in WebAssembly.**
Runs in the browser, in a Web Worker and in Node. No dependencies, MIT.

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
npm install ssa-analyzer
```

## Use

In the browser, with any file the user drops:

```js
import { analyze } from 'ssa-analyzer';

const ctx = new AudioContext();
const audio = await ctx.decodeAudioData(await file.arrayBuffer());
const f = await analyze(audio);          // an AudioBuffer, or Float32Array(s) + sample rate

console.log(f.bpm, f.keyName, f.lufs);   // 130.01 'A minor' -15.04
```

In Node, with samples you decoded yourself:

```js
import { analyze } from 'ssa-analyzer';

const f = await analyze([left, right], 48000);   // or analyze(mono, 48000)
```

The WebAssembly is inlined in the module, so there is no `.wasm` file to serve or configure in a bundler.
A three-minute stereo track takes about four seconds; run it in a Web Worker to keep the page responsive.

## What you get

| field | |
|---|---|
| `bpm`, `bpmConfidence` | tempo; confidence 0.5 = coin toss against the octave neighbours, 1 = certain |
| `key`, `scale`, `keyName`, `keyStrength` | e.g. `'A'`, `'minor'`, `'A minor'`; strength = probability among all 24 keys; `null` when nothing tonal was heard |
| `tuningCents` | reference pitch relative to A440 |
| `lufs`, `lra` | integrated loudness (ITU-R BS.1770-4) and loudness range (EBU Tech 3342) |
| `truePeakDb`, `samplePeakDb`, `rmsDb`, `crestFactor` | peaks and level |
| `centroidHz`, `rolloffHz`, `contrastDb`, `spectralFlux` | spectral shape |
| `chroma`, `tonalClarity` | 12-bin pitch-class profile (C first) and how diatonic it is |
| `attackDensity`, `zeroCrossingRate`, `dynamicComplexity`, `duration` | rhythm and dynamics |

TypeScript types are included.

## License

MIT © 2026 SIA SixStarAudio
