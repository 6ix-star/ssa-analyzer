// Copyright (c) 2026 Timur Maisuradze, SIA SixStarAudio
// SPDX-License-Identifier: MIT
// Python binding: ssa_analyzer._core.analyze_channels(left, right, sample_rate) -> dict.
#include "ssa/analyzer.h"

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>

namespace nb = nanobind;
using namespace nb::literals;
using Channel = nb::ndarray<const float, nb::ndim<1>, nb::c_contig, nb::device::cpu>;

static nb::dict analyzeChannels(Channel left, nb::object rightObj, float sampleRate) {
    const float* right = nullptr;
    Channel r;
    if (!rightObj.is_none()) {
        r = nb::cast<Channel>(rightObj);
        if (r.shape(0) != left.shape(0)) throw nb::value_error("left and right must be the same length");
        right = r.data();
    }
    if (!(sampleRate > 0)) throw nb::value_error("sample_rate must be positive");
    if (left.shape(0) > 0x7fffffff) throw nb::value_error("the signal is too long");

    ssa::Features f;
    {
        nb::gil_scoped_release unlocked;
        f = ssa::analyze(left.data(), right, (int)left.shape(0), sampleRate);
    }

    nb::dict d;
    d["duration"] = f.duration;
    d["bpm"] = f.bpm;
    d["bpm_confidence"] = f.bpmConfidence;
    d["key_index"] = f.key;
    d["scale_index"] = f.scale;
    d["key_strength"] = f.keyStrength;
    d["tuning_cents"] = f.tuningCents;
    d["lufs"] = f.integratedLufs;
    d["lra"] = f.loudnessRange;
    d["true_peak_db"] = f.truePeakDb;
    d["sample_peak_db"] = f.samplePeakDb;
    d["rms_db"] = f.rmsDb;
    d["crest_factor"] = f.crestFactor;
    d["centroid_hz"] = f.centroidHz;
    d["rolloff_hz"] = f.rolloffHz;
    d["contrast_db"] = f.contrastDb;
    d["spectral_flux"] = f.spectralFlux;
    nb::list chroma;
    for (double c : f.chroma) chroma.append(c);
    d["chroma"] = chroma;
    d["tonal_clarity"] = f.tonalClarity;
    d["attack_density"] = f.attackDensity;
    d["zero_crossing_rate"] = f.zeroCrossingRate;
    d["dynamic_complexity"] = f.dynamicComplexity;
    return d;
}

NB_MODULE(_core, m) {
    m.def("analyze_channels", &analyzeChannels, "left"_a, "right"_a.none(), "sample_rate"_a);
}
