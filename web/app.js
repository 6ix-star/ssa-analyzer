// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
const KEYS = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];
const $ = (id) => document.getElementById(id);
const drop = $('drop');
const worker = new Worker('worker.js');

function confidence(c) {
  if (c >= 0.555) return 'confident';
  if (c >= 0.537) return 'fairly sure';
  return 'could be half or double';
}

function show(name, f, ms) {
  $('name').textContent = name;
  $('time').textContent = `${f.duration.toFixed(1)} s of audio analysed in ${Math.round(ms)} ms, locally`;
  $('bpm').textContent = f.bpm > 0 ? f.bpm.toFixed(1) : '—';
  $('bpmConf').textContent = f.bpm > 0 ? `BPM · ${confidence(f.bpmConfidence)}` : 'no steady pulse';
  $('key').textContent = f.key >= 0 ? `${KEYS[f.key]} ${f.scale ? 'minor' : 'major'}` : '—';
  $('keyConf').textContent = f.key >= 0 ? `${Math.round(f.keyStrength * 100)}% of the 24 keys' probability` : 'nothing tonal heard';
  $('lufs').textContent = `${f.lufs.toFixed(1)} LUFS`;
  $('lra').textContent = `${f.lra.toFixed(1)} LU`;
  $('tp').textContent = `${f.truePeakDb.toFixed(2)} dBTP`;
  $('crest').textContent = `${(20 * Math.log10(f.crestFactor)).toFixed(1)} dB`;
  $('centroid').textContent = `${Math.round(f.centroidHz)} Hz`;
  $('attacks').textContent = `${f.attackDensity.toFixed(1)} / s`;
  $('dyn').textContent = `${f.dynamicComplexity.toFixed(1)} dB`;
  $('tuning').textContent = `${f.tuningCents >= 0 ? '+' : ''}${Math.round(f.tuningCents)} cents`;

  const max = Math.max(...f.chroma, 1e-9);
  $('bars').replaceChildren(...f.chroma.map((v, i) => {
    const col = document.createElement('div');
    const bar = document.createElement('i');
    bar.style.height = `${(v / max) * 100}%`;
    if (i === f.key) bar.className = 'tonic';
    const label = document.createElement('span');
    label.textContent = KEYS[i];
    col.append(bar, label);
    return col;
  }));
  $('result').hidden = false;
}

async function analyse(file) {
  drop.classList.add('busy');
  drop.querySelector('strong').textContent = 'Listening…';
  try {
    const ctx = new AudioContext();
    const audio = await ctx.decodeAudioData(await file.arrayBuffer());
    ctx.close();
    const left = audio.getChannelData(0);
    const right = audio.numberOfChannels > 1 ? audio.getChannelData(1) : null;
    const result = await new Promise((resolve) => {
      worker.onmessage = ({ data }) => resolve(data);
      worker.postMessage({ left, right, sampleRate: audio.sampleRate });
    });
    show(file.name, result.features, result.ms);
  } catch (e) {
    alert(`Could not decode this file: ${e.message}`);
  } finally {
    drop.classList.remove('busy');
    drop.querySelector('strong').textContent = 'Drop another file';
  }
}

$('file').addEventListener('change', (e) => e.target.files[0] && analyse(e.target.files[0]));
drop.addEventListener('dragover', (e) => { e.preventDefault(); drop.classList.add('over'); });
drop.addEventListener('dragleave', () => drop.classList.remove('over'));
drop.addEventListener('drop', (e) => {
  e.preventDefault();
  drop.classList.remove('over');
  if (e.dataTransfer.files[0]) analyse(e.dataTransfer.files[0]);
});
