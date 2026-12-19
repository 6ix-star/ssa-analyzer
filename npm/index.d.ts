// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
export type Key = 'C' | 'C#' | 'D' | 'Eb' | 'E' | 'F' | 'F#' | 'G' | 'Ab' | 'A' | 'Bb' | 'B';

export interface Features {
  /** Seconds. */
  duration: number;
  /** 0 when no pulse was found. */
  bpm: number;
  /** 0.5 = coin toss against the octave neighbours, 1 = certain. */
  bpmConfidence: number;
  /** null when nothing tonal was heard. */
  key: Key | null;
  scale: 'major' | 'minor' | null;
  /** For example "A minor". */
  keyName: string | null;
  /** Probability of the winning key among all 24. */
  keyStrength: number;
  /** Reference pitch relative to A440, cents. */
  tuningCents: number;
  /** Integrated loudness, LUFS (ITU-R BS.1770-4). */
  lufs: number;
  /** Loudness range, LU (EBU Tech 3342). */
  lra: number;
  /** dBTP (BS.1770-4 Annex 2). */
  truePeakDb: number;
  samplePeakDb: number;
  rmsDb: number;
  /** Peak / RMS, linear. */
  crestFactor: number;
  centroidHz: number;
  /** 85% of the spectral energy lies below. */
  rolloffHz: number;
  contrastDb: number;
  spectralFlux: number;
  /** 0 = flat chroma, 1 = purely diatonic. */
  tonalClarity: number;
  /** Onsets per second. */
  attackDensity: number;
  /** Sign changes per sample. */
  zeroCrossingRate: number;
  /** dB. */
  dynamicComplexity: number;
  /** Pitch-class profile, C first, sums to 1. */
  chroma: number[];
}

export interface AudioBufferLike {
  numberOfChannels: number;
  sampleRate: number;
  getChannelData(channel: number): Float32Array;
}

export function init(): Promise<unknown>;
export function analyze(audio: Float32Array | [Float32Array, Float32Array?] | AudioBufferLike, sampleRate?: number): Promise<Features>;
