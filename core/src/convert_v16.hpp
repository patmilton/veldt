#pragma once
// v16 -> v17 conversion of brains and genomes, shared by snapshot.cpp and
// family.cpp. Produces the frozen v17 types; convert_v17.hpp takes them on
// to the current layout. v17 added an 8th output (call pitch) and widened the senses
// from 80 to 96 columns (slot 79 is the heard pitch), so every input- and
// output-indexed array is re-laid out.
//
// Converted brains have zero weights into the new pitch output and from the
// new sense: they call at mid pitch (sigmoid 0 = 0.5), which carries and
// costs about what a call did before v17.

#include <algorithm>

#include "veldt/genome.hpp"
#include "snapshot_v16.hpp"
#include "snapshot_v17.hpp"

namespace veldt::conv17 {

constexpr int kOldIn = v16::kInputs, kOldOut = v16::kOutputs;
constexpr int kInputs = v17::kInputs, kOutputs = v17::kOutputs, kMaxHidden = v17::kMaxHidden;
static_assert(v16::kMaxHidden == kMaxHidden && kOldIn <= kInputs && kOldOut <= kOutputs);
using Genome = v17::Genome;
using Brain = v17::Brain;

// [rows][old_cols] -> [rows][new_cols], new columns zero.
template <size_t NO, size_t NN>
void widen_rows(std::array<float, NN>& n, const std::array<float, NO>& o, int rows, int old_cols, int new_cols) {
    n.fill(0.0f);
    for (int r = 0; r < rows; ++r)
        for (int i = 0; i < old_cols; ++i)
            n[static_cast<size_t>(r * new_cols + i)] = o[static_cast<size_t>(r * old_cols + i)];
}

inline Genome genome(const v16::Genome& o) {
    Genome g;
    widen_rows(g.w_in, o.w_in, kMaxHidden, kOldIn, kInputs);
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out.fill(0.0f);
    std::copy(o.w_out.begin(), o.w_out.end(), g.w_out.begin());  // [output][hidden]: old outputs first
    widen_rows(g.w_direct, o.w_direct, kOldOut, kOldIn, kInputs);
    g.b_out.fill(0.0f);
    std::copy(o.b_out.begin(), o.b_out.end(), g.b_out.begin());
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
    return g;
}

inline Brain brain(const v16::Brain& o) {
    Brain b;
    b.h = o.h;
    b.raw.fill(0.0f);
    std::copy(o.raw.begin(), o.raw.end(), b.raw.begin());
    b.dw_out.fill(0.0f);
    std::copy(o.dw_out.begin(), o.dw_out.end(), b.dw_out.begin());
    b.e_out.fill(0.0f);
    std::copy(o.e_out.begin(), o.e_out.end(), b.e_out.begin());
    widen_rows(b.dw_direct, o.dw_direct, kOldOut, kOldIn, kInputs);
    widen_rows(b.e_direct, o.e_direct, kOldOut, kOldIn, kInputs);
    b.x.fill(0.0f);
    std::copy(o.x.begin(), o.x.end(), b.x.begin());
    b.pleasure = o.pleasure;
    b.last_health = o.last_health;
    // Value features: hidden state first, then the senses.
    b.v_w.fill(0.0f);
    b.v_e.fill(0.0f);
    for (int k = 0; k < kMaxHidden + kOldIn; ++k) {
        b.v_w[static_cast<size_t>(k)] = o.v_w[static_cast<size_t>(k)];
        b.v_e[static_cast<size_t>(k)] = o.v_e[static_cast<size_t>(k)];
    }
    // The value guess no longer reads the noise sense (v17).
    b.v_w[static_cast<size_t>(kMaxHidden + in::kNoise)] = 0.0f;
    b.v_e[static_cast<size_t>(kMaxHidden + in::kNoise)] = 0.0f;
    b.v_prev = o.v_prev;
    b.delta = o.delta;
    return b;
}

template <size_t NN, size_t NO>
std::array<float, NN> widen(const std::array<float, NO>& o) {
    std::array<float, NN> n{};
    std::copy(o.begin(), o.end(), n.begin());
    return n;
}

}  // namespace veldt::conv17
