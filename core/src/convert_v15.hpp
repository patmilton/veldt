#pragma once
// v15 -> v16 conversion of brains and genomes, shared by snapshot.cpp and
// family.cpp. Produces the frozen v16 types; convert_v16.hpp takes them on to
// the current layout. v16 raised kMaxHidden from 24 to 40 (so every hidden-indexed
// array is re-laid out), added per-neuron leak and the fov gene to Genome,
// and swapped Brain's running reward average for a learned value.
//
// Converted genomes keep leak = 1 (the old instant neurons) and the world's
// old fixed sight cone, so their behaviour carries over unchanged.

#include <algorithm>
#include <cstring>

#include "snapshot_v15.hpp"
#include "snapshot_v16.hpp"

namespace veldt::conv16 {

constexpr int kOldH = v15::kMaxHidden;
constexpr int kInputs = v16::kInputs, kOutputs = v16::kOutputs, kMaxHidden = v16::kMaxHidden, kMinHidden = 1;
static_assert(v15::kInputs == kInputs && v15::kOutputs == kOutputs && kOldH <= kMaxHidden);
using Genome = v16::Genome;
using Brain = v16::Brain;

inline Genome genome(const v15::Genome& o, float fov) {
    Genome g;
    g.w_in.fill(0.0f);
    g.w_rec.fill(0.0f);
    g.b_hidden.fill(0.0f);
    g.w_out.fill(0.0f);
    for (int j = 0; j < kOldH; ++j) {
        for (int i = 0; i < kInputs; ++i) g.w_in[static_cast<size_t>(j * kInputs + i)] = o.w_in[static_cast<size_t>(j * kInputs + i)];
        for (int k = 0; k < kOldH; ++k) g.w_rec[static_cast<size_t>(j * kMaxHidden + k)] = o.w_rec[static_cast<size_t>(j * kOldH + k)];
        g.b_hidden[static_cast<size_t>(j)] = o.b_hidden[static_cast<size_t>(j)];
        for (int out = 0; out < kOutputs; ++out)
            g.w_out[static_cast<size_t>(out * kMaxHidden + j)] = o.w_out[static_cast<size_t>(out * kOldH + j)];
    }
    g.w_direct = o.w_direct;
    g.b_out = o.b_out;
    g.hidden = std::clamp(o.hidden, kMinHidden, kOldH);
    g.size = o.size;
    g.speed = o.speed;
    g.vision = o.vision;
    g.hue = o.hue;
    g.kin_tag = o.kin_tag;
    g.coat = o.coat;
    g.diet = o.diet;
    g.plasticity = o.plasticity;
    g.leak.fill(1.0f);
    g.fov = fov;
    return g;
}

inline Brain brain(const v15::Brain& o) {
    Brain b;
    for (int j = 0; j < kOldH; ++j) b.h[static_cast<size_t>(j)] = o.h[static_cast<size_t>(j)];
    b.raw = o.raw;
    for (int out = 0; out < kOutputs; ++out)
        for (int j = 0; j < kOldH; ++j) {
            b.dw_out[static_cast<size_t>(out * kMaxHidden + j)] = o.dw_out[static_cast<size_t>(out * kOldH + j)];
            b.e_out[static_cast<size_t>(out * kMaxHidden + j)] = o.e_out[static_cast<size_t>(out * kOldH + j)];
        }
    b.dw_direct = o.dw_direct;
    b.e_direct = o.e_direct;
    b.x = o.x;
    b.pleasure = o.pleasure;
    b.last_health = o.last_health;
    return b;  // learned value starts from zero
}

}  // namespace veldt::conv16
