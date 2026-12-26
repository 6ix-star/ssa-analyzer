// Copyright (c) 2026 SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Runs the tempo and key detectors over a list of files, in parallel.
//
//   tempokey-bench --list files.tsv [--threads N] [--only key|tempo] [--dump]
//                  [--weights file] [--spec dir] [--set name=value ...]
//
// Each input line is `id<TAB>path`, the file raw 16-bit mono PCM at 11025 Hz (eval.py
// decodes them). Each output line is `id bpm confidence key scale strength tuning`,
// followed with --dump by the 24-number chroma the trainer learns from.
#include "ssa/analyzer.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

using namespace ssa;

static bool setParam(TempoKeyParams& p, const std::string& kv) {
    const auto eq = kv.find('=');
    if (eq == std::string::npos) return false;
    const std::string k = kv.substr(0, eq);
    const double v = std::atof(kv.c_str() + eq + 1);
    const std::map<std::string, float*> floats = {
        { "minHz", &p.minHz }, { "maxHz", &p.maxHz }, { "bassMaxHz", &p.bassMaxHz }, { "harmDecay", &p.harmDecay },
        { "peakFloorDb", &p.peakFloorDb }, { "chromaGamma", &p.chromaGamma }, { "minorBias", &p.minorBias },
        { "fluxGamma", &p.fluxGamma }, { "minBpm", &p.minBpm }, { "maxBpm", &p.maxBpm },
        { "priorBpm", &p.priorBpm }, { "priorOctaves", &p.priorOctaves }, { "stayBias", &p.stayBias },
    };
    const std::map<std::string, int*> ints = {
        { "keyFrame", &p.keyFrame }, { "keyHop", &p.keyHop }, { "harmonics", &p.harmonics },
        { "onsetFrame", &p.onsetFrame }, { "onsetHop", &p.onsetHop }, { "bands", &p.bands }, { "pulses", &p.pulses },
    };
    if (k == "estimateTuning") { p.estimateTuning = v != 0; return true; }
    if (k == "keyNet") { p.keyNet = v != 0; return true; }
    if (k == "tempoNet") { p.tempoNet = v != 0; return true; }
    if (auto it = floats.find(k); it != floats.end()) { *it->second = (float)v; return true; }
    if (auto it = ints.find(k); it != ints.end()) { *it->second = (int)v; return true; }
    return false;
}

static std::vector<float> readPcm(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<float> x(raw.size() / 2);
    for (size_t i = 0; i < x.size(); ++i) {
        int16_t s;
        std::memcpy(&s, &raw[2 * i], 2);
        x[i] = s / 32768.f;
    }
    return x;
}

int main(int argc, char** argv) {
    TempoKeyParams p;
    std::string list, only, specDir, melDir;
    bool dump = false;
    std::vector<float> weights;
    int threads = (int)std::thread::hardware_concurrency();
    for (int a = 1; a < argc; ++a) {
        const std::string s = argv[a];
        if (s == "--list" && a + 1 < argc) list = argv[++a];
        else if (s == "--threads" && a + 1 < argc) threads = std::atoi(argv[++a]);
        else if (s == "--only" && a + 1 < argc) only = argv[++a];
        else if (s == "--dump") dump = true;
        else if (s == "--spec" && a + 1 < argc) specDir = argv[++a];
        else if (s == "--mel" && a + 1 < argc) melDir = argv[++a];
        else if (s == "--weights" && a + 1 < argc) {
            std::ifstream wf(argv[++a]);
            for (float v; wf >> v;) weights.push_back(v);
            if (weights.size() != 48) { std::fprintf(stderr, "a weights file holds 48 numbers\n"); return 2; }
        } else if (s == "--set" && a + 1 < argc) {
            if (!setParam(p, argv[++a])) { std::fprintf(stderr, "unknown parameter %s\n", argv[a]); return 2; }
        } else {
            std::fprintf(stderr, "usage: tempokey-bench --list files.tsv [--threads N] [--only key|tempo] [--dump] [--weights f] [--set k=v]...\n");
            return 2;
        }
    }
    if (!weights.empty()) p.keyWeights = weights.data();

    std::vector<std::pair<std::string, std::string>> items;
    std::ifstream in(list);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.find('\t');
        if (tab != std::string::npos) items.emplace_back(line.substr(0, tab), line.substr(tab + 1));
    }

    std::vector<std::string> out(items.size());
    std::atomic<size_t> next{ 0 };
    auto work = [&] {
        for (size_t j; (j = next++) < items.size();) {
            const std::vector<float> x = readPcm(items[j].second);
            const TempoResult t = only == "key" || only == "none" ? TempoResult() : detectTempo(x.data(), (int)x.size(), p);
            const KeyResult k = only == "tempo" || only == "none" ? KeyResult() : detectKey(x.data(), (int)x.size(), p);
            if (!specDir.empty()) {
                // The network's input, for bench/train_keynet.py: frames x kKeyBands float32.
                std::vector<float> spec;
                keySpectrogram(x.data(), (int)x.size(), k.tuningCents, spec);
                std::ofstream(specDir + "/" + items[j].first + ".f32", std::ios::binary)
                    .write((const char*)spec.data(), (std::streamsize)(spec.size() * sizeof(float)));
            }
            if (!melDir.empty()) {
                std::vector<float> mel;
                tempoSpectrogram(x.data(), (int)x.size(), mel);
                std::ofstream(melDir + "/" + items[j].first + ".f32", std::ios::binary)
                    .write((const char*)mel.data(), (std::streamsize)(mel.size() * sizeof(float)));
            }
            char buf[256];
            std::snprintf(buf, sizeof buf, "%s\t%.3f\t%.3f\t%d\t%d\t%.4f\t%.1f", items[j].first.c_str(),
                          t.bpm, t.confidence, k.key, k.scale, k.strength, k.tuningCents);
            out[j] = buf;
            if (dump)
                for (int c = 0; c < 24; ++c) {
                    std::snprintf(buf, sizeof buf, "\t%.4f", c < 12 ? k.chroma[c] : k.bassChroma[c - 12]);
                    out[j] += buf;
                }
        }
    };
    std::vector<std::thread> pool;
    for (int t = 0; t < std::max(1, threads); ++t) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    for (const auto& s : out) std::printf("%s\n", s.c_str());
    return 0;
}
