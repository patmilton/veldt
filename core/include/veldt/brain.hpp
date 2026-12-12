#pragma once
// Small recurrent network: inputs -> hidden (with recurrence) -> outputs,
// plus direct input -> output links that make early evolution much easier.
// Phase 2 adds Hebbian plasticity on top of these evolved weights.

#include <array>

#include "veldt/genome.hpp"

namespace veldt {

struct Brain {
    std::array<float, kMaxHidden> h{};    // hidden state, carried between ticks
    std::array<float, kOutputs> raw{};    // pre-activation outputs from the last step

    // Runs one step. Writes raw outputs into `raw` and returns them.
    const std::array<float, kOutputs>& step(const Genome& g, const std::array<float, kInputs>& x);
    void reset() { h.fill(0.0f); raw.fill(0.0f); }
};

}  // namespace veldt
