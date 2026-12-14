// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
const KEYS = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];
const $ = (id) => document.getElementById(id);
const worker = new Worker('worker.js');
const BARS = 44;
let bars = null, shown = new Array(BARS).fill(0), t0 = performance.now();

// ── the spectrum panel ───────────────────────────────────────────────────────
function fft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a);
    for (let i = 0; i < n; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const p = i + k, q = p + len / 2;
        const xr = re[q] * cr - im[q] * ci, xi = re[q] * ci + im[q] * cr;
        re[q] = re[p] - xr; im[q] = im[p] - xi; re[p] += xr; im[p] += xi;
        const nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
      }
    }
  }
}

// The track's average spectrum in log-spaced bands, 30 Hz to 16 kHz, scaled 0..1.
function spectrumOf(x, rate) {
  const N = 4096, frames = Math.min(64, Math.floor(x.length / N));
  const power = new Float64Array(N / 2);
  const re = new Float64Array(N), im = new Float64Array(N);
  for (let f = 0; f < frames; f++) {
    const at = Math.floor((x.length - N) * (f + 0.5) / frames);
    for (let i = 0; i < N; i++) { re[i] = x[at + i] * (0.5 - 0.5 * Math.cos(2 * Math.PI * i / (N - 1))); im[i] = 0; }
    fft(re, im);
    for (let k = 0; k < N / 2; k++) power[k] += re[k] * re[k] + im[k] * im[k];
  }
  const out = [];
  for (let b = 0; b < BARS; b++) {
    const lo = 30 * Math.pow(16000 / 30, b / BARS), hi = 30 * Math.pow(16000 / 30, (b + 1) / BARS);
    let s = 0, n = 0;
    for (let k = Math.floor(lo * N / rate); k <= Math.ceil(hi * N / rate) && k < N / 2; k++) { s += power[k]; n++; }
    // A +3 dB/octave tilt, as a meter shows a mix: pink noise reads flat.
    out.push(10 * Math.log10(s / Math.max(1, n) + 1e-20) + 10 * Math.log10(Math.sqrt(lo * hi) / 1000));
  }
  const top = Math.max(...out);
  return out.map((d) => Math.max(0.03, 1 + (d - top) / 42));
}

function drawSpectrum() {
  const c = $('spectrum'), dpr = window.devicePixelRatio || 1;
  const W = c.clientWidth, H = W * 300 / 620;
  if (c.width !== Math.round(W * dpr)) { c.width = Math.round(W * dpr); c.height = Math.round(H * dpr); }
  const g = c.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, W, H);
  const t = (performance.now() - t0) / 1000, gap = 3, w = (W - gap * (BARS - 1)) / BARS;
  for (let i = 0; i < BARS; i++) {
    const idle = 0.32 + 0.26 * Math.exp(-((i - 13) ** 2) / 90) + 0.18 * Math.exp(-((i - 30) ** 2) / 60)
               - i * 0.004 + 0.05 * Math.sin(t * 1.3 + i * 0.55) + 0.03 * Math.sin(t * 2.1 - i * 0.9);
    const target = bars ? bars[i] : idle;
    shown[i] += (target - shown[i]) * 0.12;
    const h = Math.max(2, shown[i] * (H - 8));
    const grad = g.createLinearGradient(0, H - h, 0, H);
    grad.addColorStop(0, `rgba(0,212,255,${0.65 + 0.35 * shown[i]})`);
    grad.addColorStop(1, 'rgba(0,140,180,.55)');
    g.fillStyle = grad;
    g.fillRect(i * (w + gap), H - h, w, h);
  }
  requestAnimationFrame(drawSpectrum);
}
requestAnimationFrame(drawSpectrum);

// ── results ──────────────────────────────────────────────────────────────────
function confidence(c) {
  if (c >= 0.555) return 'High';
  if (c >= 0.537) return 'Fair';
  return 'Could be ½ or 2×';
}

function wheel(chroma, key) {
  const svg = $('wheel'), max = Math.max(...chroma, 1e-9), ns = 'http://www.w3.org/2000/svg';
  const el = (tag, attrs, text) => {
    const e = document.createElementNS(ns, tag);
    for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
    if (text) e.textContent = text;
    return e;
  };
  const parts = [el('circle', { r: 92, fill: 'none', stroke: 'rgba(255,255,255,.06)' }), el('circle', { r: 46, fill: 'none', stroke: 'rgba(255,255,255,.05)' })];
  chroma.forEach((v, i) => {
    const a = (i / 12) * Math.PI * 2 - Math.PI / 2, len = 22 + 70 * (v / max);
    const on = i === key;
    parts.push(el('line', { x1: Math.cos(a) * 20, y1: Math.sin(a) * 20, x2: Math.cos(a) * len, y2: Math.sin(a) * len,
      stroke: on ? '#f0abfc' : `rgba(192,132,252,${0.3 + 0.6 * v / max})`, 'stroke-width': on ? 9 : 7, 'stroke-linecap': 'round' }));
    parts.push(el('text', { x: Math.cos(a) * 112, y: Math.sin(a) * 112, class: on ? 'on' : '' }, KEYS[i]));
  });
  parts.push(el('circle', { r: 17, fill: '#0d1016', stroke: 'rgba(240,171,252,.35)' }));
  parts.push(el('text', { x: 0, y: 0, class: 'center' }, key >= 0 ? KEYS[key] : '—'));
  svg.replaceChildren(...parts);
}

function show(name, f, ms) {
  const set = (id, text) => { $(id).textContent = text; };
  set('name', name);
  set('time', `${f.duration.toFixed(1)} s analysed in ${Math.round(ms)} ms, on this computer`);
  set('bpm', f.bpm > 0 ? f.bpm.toFixed(1) : '—');
  set('bpmConf', f.bpm > 0 ? confidence(f.bpmConfidence) : 'No steady pulse');
  set('bpmAlt', f.bpm > 0 ? `${(f.bpm / 2).toFixed(1)} / ${(f.bpm * 2).toFixed(1)}` : '—');
  set('attacks', `${f.attackDensity.toFixed(1)} / s`);
  set('key', f.key >= 0 ? `${KEYS[f.key]} ${f.scale ? 'min' : 'maj'}` : '—');
  set('keyConf', f.key >= 0 ? `${Math.round(f.keyStrength * 100)}%` : '—');
  set('tuning', `${f.tuningCents >= 0 ? '+' : ''}${Math.round(f.tuningCents)} cents`);
  set('clarity', `${Math.round(f.tonalClarity * 100)}%`);
  set('lufs', f.lufs.toFixed(1));
  set('lra', `${f.lra.toFixed(1)} LU`);
  set('tp', `${f.truePeakDb.toFixed(2)} dBTP`);
  set('peaks', `${f.samplePeakDb.toFixed(1)} · ${f.rmsDb.toFixed(1)} dBFS`);
  set('crest', `${(20 * Math.log10(f.crestFactor)).toFixed(1)} dB`);
  set('centroid', `${Math.round(f.centroidHz)} Hz`);
  set('rolloff', `${Math.round(f.rolloffHz)} Hz`);
  set('contrast', `${f.contrastDb.toFixed(1)} dB`);
  set('flux', f.spectralFlux.toFixed(4));
  set('dyn', `${f.dynamicComplexity.toFixed(1)} dB`);
  set('zcr', f.zeroCrossingRate.toFixed(4));
  wheel(f.chroma, f.key);
  $('results').hidden = false;
}

async function analyse(file) {
  $('tool').classList.add('busy');
  $('dropTitle').textContent = 'Listening…';
  $('dropSub').textContent = file.name;
  try {
    const ctx = new AudioContext();
    const audio = await ctx.decodeAudioData(await file.arrayBuffer());
    ctx.close();
    const left = audio.getChannelData(0);
    const right = audio.numberOfChannels > 1 ? audio.getChannelData(1) : null;
    const mono = right ? left.map((v, i) => (v + right[i]) / 2) : left;
    bars = spectrumOf(mono, audio.sampleRate);
    const result = await new Promise((resolve) => {
      worker.onmessage = ({ data }) => resolve(data);
      worker.postMessage({ left, right, sampleRate: audio.sampleRate });
    });
    show(file.name, result.features, result.ms);
    $('dropTitle').textContent = 'Drop another track';
    $('dropSub').textContent = 'WAV, MP3, FLAC, AAC or OGG · analysed on your computer';
  } catch (e) {
    $('dropTitle').textContent = 'Could not decode this file';
    $('dropSub').textContent = e.message;
  } finally {
    $('tool').classList.remove('busy');
  }
}

const drop = $('drop');
$('file').addEventListener('change', (e) => e.target.files[0] && analyse(e.target.files[0]));
for (const el of [drop, $('tool')]) {
  el.addEventListener('dragover', (e) => { e.preventDefault(); drop.classList.add('over'); });
  el.addEventListener('dragleave', () => drop.classList.remove('over'));
  el.addEventListener('drop', (e) => {
    e.preventDefault();
    drop.classList.remove('over');
    if (e.dataTransfer.files[0]) analyse(e.dataTransfer.files[0]);
  });
}
