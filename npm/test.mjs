// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Smoke test: a 120 BPM click with an A minor triad on every beat must read as 120 BPM, A minor.
import assert from 'node:assert/strict';
import { analyze } from './index.js';

const rate = 44100, seconds = 20, n = rate * seconds;
const left = new Float32Array(n);
const triad = [220, 261.63, 329.63];
for (let i = 0; i < n; i++) {
  const t = i / rate, beat = t % 0.5;
  const env = Math.exp(-beat * 6);
  let s = 0;
  for (const f of triad) s += Math.sin(2 * Math.PI * f * t);
  left[i] = 0.2 * env * s / 3 + (beat < 0.01 ? 0.5 * Math.sin(2 * Math.PI * 1000 * t) : 0);
}

const f = await analyze(left, rate);
console.log(`${f.bpm.toFixed(2)} BPM, ${f.keyName}, ${f.lufs.toFixed(1)} LUFS`);
assert.ok(Math.abs(f.bpm - 120) < 0.5, `bpm ${f.bpm}`);
assert.equal(f.keyName, 'A minor');
assert.equal(f.chroma.length, 12);
console.log('ok');
