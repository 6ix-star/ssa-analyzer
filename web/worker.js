// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
importScripts('analyzer.js');

const ready = createAnalyzer();

onmessage = async ({ data: { left, right, sampleRate } }) => {
  const m = await ready;
  const n = left.length;
  const l = m._malloc(n * 4);
  const r = right ? m._malloc(n * 4) : 0;
  const out = m._malloc(40 * 8);
  m.HEAPF32.set(left, l >> 2);
  if (r) m.HEAPF32.set(right, r >> 2);

  const t0 = performance.now();
  m._ssa_analyze(l, r, n, sampleRate, out);
  const ms = performance.now() - t0;

  const v = Array.from(m.HEAPF64.subarray(out >> 3, (out >> 3) + 33));
  m._free(l);
  if (r) m._free(r);
  m._free(out);

  const names = ['duration', 'bpm', 'bpmConfidence', 'key', 'scale', 'keyStrength', 'tuningCents',
    'lufs', 'lra', 'truePeakDb', 'samplePeakDb', 'rmsDb', 'crestFactor', 'centroidHz', 'rolloffHz',
    'contrastDb', 'spectralFlux', 'tonalClarity', 'attackDensity', 'zeroCrossingRate', 'dynamicComplexity'];
  const f = Object.fromEntries(names.map((k, i) => [k, v[i]]));
  f.chroma = v.slice(21, 33);
  postMessage({ features: f, ms });
};
