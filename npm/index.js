// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
import createModule from './dist/analyzer.mjs';

const KEYS = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];
const FIELDS = ['duration', 'bpm', 'bpmConfidence', 'key', 'scale', 'keyStrength', 'tuningCents',
  'lufs', 'lra', 'truePeakDb', 'samplePeakDb', 'rmsDb', 'crestFactor', 'centroidHz', 'rolloffHz',
  'contrastDb', 'spectralFlux', 'tonalClarity', 'attackDensity', 'zeroCrossingRate', 'dynamicComplexity'];

let ready = null;

/** Loads the WebAssembly module. Optional: analyze() calls it on first use. */
export function init() {
  return (ready ??= createModule());
}

function channels(audio) {
  if (audio && typeof audio.getChannelData === 'function') {
    const n = audio.numberOfChannels;
    return [audio.getChannelData(0), n > 1 ? audio.getChannelData(1) : null];
  }
  if (audio instanceof Float32Array) return [audio, null];
  if (Array.isArray(audio) && audio[0] instanceof Float32Array) return [audio[0], audio[1] ?? null];
  throw new TypeError('audio must be a Float32Array, [left, right] Float32Arrays or an AudioBuffer');
}

/**
 * Analyses a whole track.
 * @param audio Float32Array (mono), [left, right] or an AudioBuffer; samples in -1..1.
 * @param sampleRate Hz; taken from the AudioBuffer when one is passed.
 */
export async function analyze(audio, sampleRate) {
  const [left, right] = channels(audio);
  const rate = sampleRate ?? audio?.sampleRate;
  if (!(rate > 0)) throw new TypeError('sampleRate is required');
  if (right && right.length !== left.length) throw new RangeError('left and right must be the same length');

  const m = await init();
  const n = left.length;
  const l = m._malloc(n * 4);
  const r = right ? m._malloc(n * 4) : 0;
  const out = m._malloc(40 * 8);
  try {
    m.HEAPF32.set(left, l >> 2);
    if (r) m.HEAPF32.set(right, r >> 2);
    m._ssa_analyze(l, r, n, rate, out);
    const v = m.HEAPF64.slice(out >> 3, (out >> 3) + 33);
    const f = Object.fromEntries(FIELDS.map((k, i) => [k, v[i]]));
    f.chroma = Array.from(v.subarray(21, 33));
    const tonal = f.key >= 0;
    f.key = tonal ? KEYS[f.key] : null;
    f.scale = tonal ? (f.scale === 1 ? 'minor' : 'major') : null;
    f.keyName = tonal ? `${f.key} ${f.scale}` : null;
    return f;
  } finally {
    m._free(l);
    if (r) m._free(r);
    m._free(out);
  }
}
