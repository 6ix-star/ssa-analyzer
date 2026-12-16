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
// The pitch-class wheel as the site draws it: twelve wedges around a ring, length by share,
// the strongest in violet, the key in the middle.
const WHEEL = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];

function wheel(values, key, scale) {
  const CX = 150, CY = 150, R_IN = 46, R_OUT = 116, R_LBL = 133;
  const max = Math.max(...values) || 1, peak = values.indexOf(max);
  const p = (ang, rad) => `${(CX + Math.cos(ang) * rad).toFixed(1)},${(CY + Math.sin(ang) * rad).toFixed(1)}`;
  let out = '';
  for (const r of [R_IN, (R_IN + R_OUT) / 2, R_OUT]) out += `<circle cx="${CX}" cy="${CY}" r="${r}" fill="none" stroke="rgba(255,255,255,0.055)"/>`;
  values.forEach((v, i) => {
    const a0 = (i * 30 - 102) * Math.PI / 180, a1 = (i * 30 - 78) * Math.PI / 180;
    const r = R_IN + (R_OUT - R_IN) * Math.max(0.04, v / max);
    const fill = i === peak ? 'rgba(168,85,247,0.85)' : i === key ? 'rgba(168,85,247,0.6)' : 'rgba(0,212,255,0.35)';
    out += `<path d="M${p(a0, R_IN)} L${p(a0, r)} A${r},${r} 0 0 1 ${p(a1, r)} L${p(a1, R_IN)} A${R_IN},${R_IN} 0 0 0 ${p(a0, R_IN)} Z" fill="${fill}"/>`;
    const al = (i * 30 - 90) * Math.PI / 180;
    out += `<text class="lb${i === peak ? ' on' : ''}" x="${(CX + Math.cos(al) * R_LBL).toFixed(1)}" y="${(CY + Math.sin(al) * R_LBL).toFixed(1)}">${WHEEL[i]}</text>`;
  });
  out += `<text class="key" x="${CX}" y="${CY - 6}">${key >= 0 ? KEYS[key] : '—'}</text>`;
  out += `<text class="mode" x="${CX}" y="${CY + 13}">${key >= 0 ? (scale ? 'MINOR' : 'MAJOR') : ''}</text>`;
  $('wheel').innerHTML = out;
}

// ── the waveform and its player ──────────────────────────────────────────────
const audio = new Audio();
let peaks = null;

function peaksOf(x, n = 1200) {
  const out = new Float32Array(n), size = x.length / n;
  let max = 1e-6;
  for (let i = 0; i < n; i++) {
    let m = 0;
    for (let j = Math.floor(i * size), e = Math.floor((i + 1) * size); j < e; j++) { const a = Math.abs(x[j]); if (a > m) m = a; }
    out[i] = m; if (m > max) max = m;
  }
  return out.map((v) => v / max);
}

function drawWave() {
  const c = $('wave');
  if (!peaks || !c.clientWidth) return;
  const dpr = window.devicePixelRatio || 1, W = c.clientWidth, H = c.clientHeight;
  if (c.width !== Math.round(W * dpr) || c.height !== Math.round(H * dpr)) { c.width = Math.round(W * dpr); c.height = Math.round(H * dpr); }
  const g = c.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, W, H);
  const bw = 3, step = 5, n = Math.floor(W / step), mid = H / 2, maxH = H * 0.86;
  const played = audio.duration ? audio.currentTime / audio.duration * W : 0;
  for (let i = 0; i < n; i++) {
    const p0 = Math.floor(i / n * peaks.length), p1 = Math.max(p0 + 1, Math.floor((i + 1) / n * peaks.length));
    let v = 0;
    for (let k = p0; k < p1; k++) if (peaks[k] > v) v = peaks[k];
    const h = Math.max(1.5, v * maxH), x = i * step;
    g.fillStyle = x < played ? '#00d4ff' : 'rgba(0,190,230,0.42)';
    g.fillRect(x, mid - h / 2, bw, h);
  }
  if (played > 0 && played < W) { g.fillStyle = '#9b87f5'; g.fillRect(played - 0.5, 2, 1, H - 4); }
}

const clock = (s) => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;
const PLAY = '<svg viewBox="0 0 24 24"><path d="M8 5v14l11-7z"/></svg>';
const PAUSE = '<svg viewBox="0 0 24 24"><path d="M7 5h4v14H7zM13 5h4v14h-4z"/></svg>';
function tick() {
  $('cur').textContent = clock(audio.currentTime || 0);
  drawWave();
  if (!audio.paused) requestAnimationFrame(tick);
}
audio.addEventListener('play', () => { $('play').innerHTML = PAUSE; $('play').classList.add('on'); tick(); });
audio.addEventListener('pause', () => { $('play').innerHTML = PLAY; $('play').classList.remove('on'); tick(); });
audio.addEventListener('ended', () => { audio.currentTime = 0; tick(); });
$('play').addEventListener('click', () => (audio.paused ? audio.play() : audio.pause()));
$('wave').addEventListener('click', (e) => {
  if (!audio.duration) return;
  const r = e.currentTarget.getBoundingClientRect();
  audio.currentTime = (e.clientX - r.left) / r.width * audio.duration;
  tick();
});
addEventListener('resize', drawWave);

function confidence(f) {
  if (!(f.bpm > 0)) return ['no steady pulse', '#f97316'];
  if (f.bpmConfidence >= 0.555) return ['high confidence', '#00d4ff'];
  const alt = ` · could also be ${Math.round(f.bpm / 2)} / ${Math.round(f.bpm * 2)}`;
  if (f.bpmConfidence >= 0.537) return ['moderate confidence' + alt, 'rgba(238,240,245,.6)'];
  return ['low confidence' + alt, '#f97316'];
}

function show(file, f, ms) {
  const set = (id, text) => { $(id).textContent = text; };
  set('name', file.name);
  set('dur', clock(f.duration));
  set('tot', clock(f.duration));
  set('cur', '0:00');
  set('time', `analysed in ${Math.round(ms)} ms, on this computer`);
  set('bpm', f.bpm > 0 ? Math.round(f.bpm) : '—');
  const [note, colour] = confidence(f);
  set('bpmConf', note);
  $('bpmConf').style.color = colour;
  set('lufs', `${f.lufs.toFixed(1)} LUFS`);
  set('lra', `${f.lra.toFixed(1)} LU`);
  set('keyConf', f.key >= 0 ? `${Math.round(f.keyStrength * 100)}%` : '—');
  set('clarity', `${Math.round(f.tonalClarity * 100)}%`);
  set('tuning', `${f.tuningCents >= 0 ? '+' : ''}${Math.round(f.tuningCents)} cents`);
  set('tp', `${f.truePeakDb.toFixed(1)} dBTP`);
  set('peak', `${f.samplePeakDb.toFixed(1)} dBFS`);
  set('rms', `${f.rmsDb.toFixed(1)} dB`);
  set('crest', `${(20 * Math.log10(f.crestFactor)).toFixed(1)} dB`);
  set('dyn', `${f.dynamicComplexity.toFixed(2)} dB`);
  set('attacks', `${f.attackDensity.toFixed(1)} / s`);
  set('zcr', f.zeroCrossingRate.toFixed(4));
  set('centroid', `${Math.round(f.centroidHz)} Hz`);
  set('rolloff', `${Math.round(f.rolloffHz)} Hz`);
  set('contrast', `${f.contrastDb.toFixed(1)} dB`);
  set('flux', f.spectralFlux.toFixed(4));
  wheel(f.chroma, f.key, f.scale);
  if (audio.src) URL.revokeObjectURL(audio.src);
  audio.src = URL.createObjectURL(file);
  $('results').hidden = false;
  drawWave();
}

async function analyse(file) {
  $('tool').classList.add('busy');
  $('dropTitle').textContent = 'Listening…';
  $('dropSub').textContent = file.name;
  try {
    const ctx = new AudioContext();
    const buf = await ctx.decodeAudioData(await file.arrayBuffer());
    ctx.close();
    const left = buf.getChannelData(0);
    const right = buf.numberOfChannels > 1 ? buf.getChannelData(1) : null;
    const mono = right ? left.map((v, i) => (v + right[i]) / 2) : left;
    bars = spectrumOf(mono, buf.sampleRate);
    peaks = peaksOf(mono);
    const result = await new Promise((resolve) => {
      worker.onmessage = ({ data }) => resolve(data);
      worker.postMessage({ left, right, sampleRate: buf.sampleRate });
    });
    show(file, result.features, result.ms);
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
