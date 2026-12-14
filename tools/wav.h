// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// Minimal RIFF/WAVE reader: PCM 16/24/32-bit and IEEE float 32/64, any channel count.
// Channels beyond the first two are dropped.
struct Wav {
    std::vector<float> left, right;   // right is empty for mono
    float sampleRate = 0;
    int channels = 0;
};

inline bool readWav(const std::string& path, Wav& out, std::string& error) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { error = "cannot open " + path; return false; }
    std::vector<uint8_t> d;
    uint8_t buf[1 << 16];
    for (size_t r; (r = std::fread(buf, 1, sizeof buf, f)) > 0;) d.insert(d.end(), buf, buf + r);
    std::fclose(f);

    auto u16 = [&](size_t i) { return (uint32_t)d[i] | (uint32_t)d[i + 1] << 8; };
    auto u32 = [&](size_t i) { return u16(i) | u16(i + 2) << 16; };
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) {
        error = "not a WAV file (convert first: ffmpeg -i input.mp3 output.wav)";
        return false;
    }

    int format = 0, channels = 0, bits = 0;
    size_t dataAt = 0, dataLen = 0;
    for (size_t i = 12; i + 8 <= d.size();) {
        const uint32_t len = u32(i + 4);
        if (!std::memcmp(d.data() + i, "fmt ", 4) && i + 24 <= d.size()) {
            format = (int)u16(i + 8);
            channels = (int)u16(i + 10);
            out.sampleRate = (float)u32(i + 12);
            bits = (int)u16(i + 22);
            if (format == 0xFFFE && len >= 40) format = (int)u16(i + 32);   // WAVE_FORMAT_EXTENSIBLE
        } else if (!std::memcmp(d.data() + i, "data", 4)) {
            dataAt = i + 8;
            dataLen = std::min<size_t>(len, d.size() - dataAt);
            break;
        }
        i += 8 + len + (len & 1);
    }
    const bool pcm = format == 1 && (bits == 16 || bits == 24 || bits == 32);
    const bool flt = format == 3 && (bits == 32 || bits == 64);
    if (!dataAt || channels < 1 || (!pcm && !flt)) { error = "unsupported WAV encoding"; return false; }

    const int bytes = bits / 8;
    const size_t frames = dataLen / ((size_t)bytes * channels);
    out.channels = channels;
    out.left.resize(frames);
    out.right.resize(channels > 1 ? frames : 0);
    auto sample = [&](size_t at) -> float {
        const uint8_t* p = d.data() + at;
        if (flt && bits == 32) { float v; std::memcpy(&v, p, 4); return v; }
        if (flt) { double v; std::memcpy(&v, p, 8); return (float)v; }
        if (bits == 16) return (int16_t)(p[0] | p[1] << 8) / 32768.f;
        if (bits == 24) return (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) / 2147483648.f;
        int32_t v; std::memcpy(&v, p, 4); return v / 2147483648.f;
    };
    for (size_t i = 0; i < frames; ++i) {
        const size_t at = dataAt + i * bytes * channels;
        out.left[i] = sample(at);
        if (channels > 1) out.right[i] = sample(at + bytes);
    }
    return true;
}
