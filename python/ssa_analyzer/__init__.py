# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
"""Tempo (BPM), key, loudness (LUFS) and spectral analysis for music.

    >>> import ssa_analyzer
    >>> f = ssa_analyzer.analyze_file("beat.wav")
    >>> f["bpm"], f["key_name"], f["lufs"]
    (130.01, 'A minor', -15.04)
"""
from __future__ import annotations

import os
import struct
from typing import Any

import numpy as np

from ._core import analyze_channels

__all__ = ["analyze", "analyze_file", "KEYS"]
__version__ = "1.0.0"

KEYS = ("C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B")


def _finish(f: dict[str, Any]) -> dict[str, Any]:
    k, s = f.pop("key_index"), f.pop("scale_index")
    tonal = k >= 0
    f["key"] = KEYS[k] if tonal else None
    f["scale"] = ("minor" if s == 1 else "major") if tonal else None
    f["key_name"] = f"{f['key']} {f['scale']}" if tonal else None
    return f


def analyze(audio: Any, sample_rate: float) -> dict[str, Any]:
    """Analyses a whole track.

    ``audio`` is a NumPy array (or anything array-like) of samples in -1..1: shape ``(n,)`` for mono,
    ``(n, channels)`` as soundfile returns it, or ``(channels, n)`` as librosa returns it. Only the first
    two channels are used. Returns a dict: bpm, key_name, lufs, true_peak_db, chroma and the rest.
    """
    x = np.asarray(audio, dtype=np.float32)
    if x.ndim == 1:
        left, right = x, None
    elif x.ndim == 2:
        if x.shape[0] <= 8 and x.shape[1] > x.shape[0]:
            x = x.T                                       # (channels, n) -> (n, channels)
        left = x[:, 0]
        right = x[:, 1] if x.shape[1] > 1 else None
    else:
        raise ValueError(f"audio must be 1-D or 2-D, got shape {x.shape}")
    if left.size == 0:
        raise ValueError("audio is empty")
    left = np.ascontiguousarray(left)
    right = None if right is None else np.ascontiguousarray(right)
    return _finish(analyze_channels(left, right, float(sample_rate)))


def analyze_file(path: str | os.PathLike[str]) -> dict[str, Any]:
    """Analyses an audio file.

    WAV (PCM 16/24/32-bit, float 32/64) is read without any extra package. Other formats (FLAC, MP3,
    OGG, ...) need ``pip install soundfile``.
    """
    path = os.fspath(path)
    try:
        audio, rate = _read_wav(path)
    except _NotWav:
        try:
            import soundfile
        except ImportError:
            raise ValueError(f"{path} is not a WAV file; install soundfile to read other formats") from None
        audio, rate = soundfile.read(path, dtype="float32", always_2d=True)
    return analyze(audio, rate)


class _NotWav(Exception):
    pass


def _read_wav(path: str) -> tuple[np.ndarray, int]:
    with open(path, "rb") as fh:
        data = fh.read()
    if len(data) < 12 or data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise _NotWav
    fmt = body = None
    at = 12
    while at + 8 <= len(data):
        cid, size = data[at:at + 4], struct.unpack_from("<I", data, at + 4)[0]
        if cid == b"fmt ":
            fmt = data[at + 8:at + 8 + size]
        elif cid == b"data":
            body = data[at + 8:at + 8 + size]
        at += 8 + size + (size & 1)
    if fmt is None or body is None:
        raise ValueError(f"{path}: no fmt or data chunk")
    tag, channels, rate = struct.unpack_from("<HHI", fmt, 0)
    bits = struct.unpack_from("<H", fmt, 14)[0]
    if tag == 0xFFFE and len(fmt) >= 26:                  # WAVE_FORMAT_EXTENSIBLE: the sub-format GUID
        tag = struct.unpack_from("<H", fmt, 24)[0]
    width = bits // 8
    frames = len(body) // (width * channels)
    raw = np.frombuffer(body, dtype=np.uint8, count=frames * width * channels)
    if tag == 3 and bits in (32, 64):
        x = raw.view("<f4" if bits == 32 else "<f8").astype(np.float32)
    elif tag == 1 and bits == 16:
        x = raw.view("<i2").astype(np.float32) / 32768.0
    elif tag == 1 and bits == 32:
        x = (raw.view("<i4") / 2147483648.0).astype(np.float32)
    elif tag == 1 and bits == 24:
        b = raw.reshape(-1, 3).astype(np.int32)
        x = ((b[:, 0] << 8 | b[:, 1] << 16 | b[:, 2] << 24) / 2147483648.0).astype(np.float32)
    else:
        raise ValueError(f"{path}: unsupported WAV encoding (format {tag}, {bits}-bit)")
    return x.reshape(frames, channels), rate
