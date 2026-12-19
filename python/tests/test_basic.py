# Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
# SPDX-License-Identifier: MIT
import struct

import numpy as np
import pytest

import ssa_analyzer

RATE = 44100


def click_track(seconds=20):
    """120 BPM: an A minor triad and a click on every beat."""
    t = np.arange(RATE * seconds) / RATE
    beat = t % 0.5
    triad = sum(np.sin(2 * np.pi * f * t) for f in (220, 261.63, 329.63)) / 3
    click = np.where(beat < 0.01, 0.5 * np.sin(2 * np.pi * 1000 * t), 0)
    return (0.2 * np.exp(-beat * 6) * triad + click).astype(np.float32)


def check(f):
    assert abs(f["bpm"] - 120) < 0.5
    assert f["key_name"] == "A minor"
    assert len(f["chroma"]) == 12
    assert -40 < f["lufs"] < 0


def test_mono():
    check(ssa_analyzer.analyze(click_track(), RATE))


@pytest.mark.parametrize("layout", ["frames_first", "channels_first"])
def test_stereo_layouts(layout):
    x = click_track()
    st = np.stack([x, x], axis=1 if layout == "frames_first" else 0)
    check(ssa_analyzer.analyze(st, RATE))


def write_wav(path, x, bits):
    if bits == 16:
        body, tag = (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes(), 1
    else:
        body, tag = x.astype("<f4").tobytes(), 3
    fmt = struct.pack("<HHIIHH", tag, 1, RATE, RATE * bits // 8, bits // 8, bits)
    with open(path, "wb") as fh:
        fh.write(b"RIFF" + struct.pack("<I", 4 + 8 + len(fmt) + 8 + len(body)) + b"WAVE")
        fh.write(b"fmt " + struct.pack("<I", len(fmt)) + fmt)
        fh.write(b"data" + struct.pack("<I", len(body)) + body)


@pytest.mark.parametrize("bits", [16, 32])
def test_wav_file(tmp_path, bits):
    p = tmp_path / f"click{bits}.wav"
    write_wav(p, click_track(), bits)
    check(ssa_analyzer.analyze_file(p))


def test_errors():
    with pytest.raises(ValueError):
        ssa_analyzer.analyze(np.zeros(0, np.float32), RATE)
    with pytest.raises(ValueError):
        ssa_analyzer.analyze(click_track(), 0)
