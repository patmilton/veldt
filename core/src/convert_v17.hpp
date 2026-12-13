#pragma once
// v17 -> v18 conversion of brains and genomes, shared by snapshot.cpp and
// family.cpp. v18 added a 9th output (call tone); the senses kept their 96
// columns (slot 80, the heard tone, was a spare zero column). Every
// output-indexed array gains a zero row at the end.
//
// Converted brains have zero weights into the tone output and from the heard
// tone: their calls sit at neutral tone (tanh 0 = 0) and they ignore the
// tone of calls they hear until mutation or learning finds it.

#include <algorithm>

#include "veldt/brain.hpp"
#include "veldt/genome.hpp"
#include "snapshot_v17.hpp"
#include "snapshot_v19.hpp"

namespace veldt::conv18 {

// Converts into the v18/v19 layout (frozen in snapshot_v19.hpp); v20 adds a
// further output on top (convert_v19.hpp).
static_assert(v17::kMaxHidden == v19::kMaxHidden && v17::kInputs == v19::kInputs && v17::kOutputs < v19::kOutputs);
constexpr int kMaxHidden = v19::kMaxHidden, kInputs = v19::kInputs, kOutputs = v19::kOutputs;

// Output-major arrays ([output][...]) keep the old rows first; new rows zero.
template <size_t NN, size_t NO>
std::array<float, NN> widen(const std::array<float, NO>& o) {
    static_assert(NO <= NN);
    std::array<float, NN> n{};
    std::copy(o.begin(), o.end(), n.begin());
    return n;
}

inline v19::Genome genome(const v17::Genome& o) {
    v19::Genome g;
    g.w_in = o.w_in;
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = widen<g.w_out.size()>(o.w_out);
    g.w_direct = widen<g.w_direct.size()>(o.w_direct);
    g.b_out = widen<g.b_out.size()>(o.b_out);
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
    // The heard tone (slot 80) was a spare column: make sure it is zero.
    for (int r = 0; r < kMaxHidden; ++r) g.w_in[static_cast<size_t>(r * kInputs + in::kHearTone)] = 0.0f;
    for (int r = 0; r < kOutputs; ++r) g.w_direct[static_cast<size_t>(r * kInputs + in::kHearTone)] = 0.0f;
    return g;
}

inline v19::Brain brain(const v17::Brain& o) {
    v19::Brain b;
    b.h = o.h;
    b.raw = widen<b.raw.size()>(o.raw);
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
    for (int r = 0; r < kOutputs; ++r) {
        b.dw_direct[static_cast<size_t>(r * kInputs + in::kHearTone)] = 0.0f;
        b.e_direct[static_cast<size_t>(r * kInputs + in::kHearTone)] = 0.0f;
    }
    b.v_w[static_cast<size_t>(kMaxHidden + in::kHearTone)] = 0.0f;
    b.v_e[static_cast<size_t>(kMaxHidden + in::kHearTone)] = 0.0f;
    return b;
}

}  // namespace veldt::conv18
