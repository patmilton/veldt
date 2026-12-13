#pragma once
// v19 -> v20 conversion of brains and genomes, shared by snapshot.cpp and
// family.cpp. v20 added a 10th output (wear); the senses kept their 96
// columns (slots 81-84, soft things in sight and what is worn, were spare
// zero columns). Every output-indexed array gains a zero row at the end.
//
// Converted genomes get a wear bias of kWearOffBias: the body slot stays
// empty unless mutation or learning finds a use for it (a zero bias would
// sit exactly at the 0.5 threshold, and exploration noise would flip it on
// and off every tick).

#include <algorithm>

#include "veldt/brain.hpp"
#include "veldt/genome.hpp"
#include "snapshot_v19.hpp"

namespace veldt::conv20 {

static_assert(v19::kMaxHidden == kMaxHidden && v19::kInputs == kInputs && v19::kOutputs + 1 == kOutputs);
constexpr float kWearOffBias = -2.0f;

template <size_t NN, size_t NO>
std::array<float, NN> widen(const std::array<float, NO>& o) {
    static_assert(NO <= NN);
    std::array<float, NN> n{};
    std::copy(o.begin(), o.end(), n.begin());
    return n;
}

inline void zero_new_senses(std::array<float, kMaxHidden * kInputs>& w_in, std::array<float, kOutputs * kInputs>& w_direct) {
    for (int k = in::kSoftLeft; k <= in::kNeighborWorn; ++k) {
        for (int r = 0; r < kMaxHidden; ++r) w_in[static_cast<size_t>(r * kInputs + k)] = 0.0f;
        for (int r = 0; r < kOutputs; ++r) w_direct[static_cast<size_t>(r * kInputs + k)] = 0.0f;
    }
}

inline Genome genome(const v19::Genome& o) {
    Genome g;
    g.w_in = o.w_in;
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = widen<g.w_out.size()>(o.w_out);
    g.w_direct = widen<g.w_direct.size()>(o.w_direct);
    g.b_out = widen<g.b_out.size()>(o.b_out);
    g.b_out[out::kWear] = kWearOffBias;
    g.hidden = o.hidden;
    g.size = o.size;
    g.speed = o.speed;
    g.vision = o.vision;
    g.hue = o.hue;
    g.kin_tag = o.kin_tag;
    g.coat = o.coat;
    g.diet = o.diet;
    g.plasticity = o.plasticity;
    g.leak = o.leak;
    g.fov = o.fov;
    zero_new_senses(g.w_in, g.w_direct);
    return g;
}

inline Brain brain(const v19::Brain& o) {
    Brain b;
    b.h = o.h;
    b.raw = widen<b.raw.size()>(o.raw);
    b.raw[out::kWear] = kWearOffBias;
    b.dw_out = widen<b.dw_out.size()>(o.dw_out);
    b.dw_direct = widen<b.dw_direct.size()>(o.dw_direct);
    b.e_out = widen<b.e_out.size()>(o.e_out);
    b.e_direct = widen<b.e_direct.size()>(o.e_direct);
    b.x = o.x;
    b.pleasure = o.pleasure;
    b.last_health = o.last_health;
    b.v_w = o.v_w;
    b.v_e = o.v_e;
    b.v_prev = o.v_prev;
    b.delta = o.delta;
    for (int k = in::kSoftLeft; k <= in::kNeighborWorn; ++k) {
        for (int r = 0; r < kOutputs; ++r) {
            b.dw_direct[static_cast<size_t>(r * kInputs + k)] = 0.0f;
            b.e_direct[static_cast<size_t>(r * kInputs + k)] = 0.0f;
        }
        b.v_w[static_cast<size_t>(kMaxHidden + k)] = 0.0f;
        b.v_e[static_cast<size_t>(kMaxHidden + k)] = 0.0f;
    }
    return b;
}

}  // namespace veldt::conv20
