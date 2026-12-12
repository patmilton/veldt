#pragma once
// Small recurrent network: inputs -> hidden (with recurrence) -> outputs,
// plus direct input -> output links that make early evolution much easier.
// On top of the evolved weights, each brain learns during its life: the
// links into the outputs (from hidden neurons and directly from senses)
// carry a learned change, trained by reward-modulated Hebbian learning with
// eligibility traces (see Config "Lifetime learning").

#include <array>

#include "veldt/genome.hpp"

namespace veldt {

struct Config;

struct Brain {
    std::array<float, kMaxHidden> h{};    // hidden state, carried between ticks
    std::array<float, kOutputs> raw{};    // pre-activation outputs from the last step

    // Lifetime learning (save format v9; fields kept at the end).
    std::array<float, kOutputs * kMaxHidden> dw_out{};   // learned change to w_out
    std::array<float, kOutputs * kInputs> dw_direct{};   // learned change to w_direct
    std::array<float, kOutputs * kMaxHidden> e_out{};    // eligibility traces
    std::array<float, kOutputs * kInputs> e_direct{};
    std::array<float, kInputs> x{};                      // senses from the last step
    float pleasure = 0.0f;                               // food and water taken in since the last step
    float last_health = -1.0f;                           // health share at the last step, -1 before the first
    float reward_base = 0.0f;                            // usual reward per step

    // Runs one step. Writes raw outputs into `raw` and returns them.
    const std::array<float, kOutputs>& step(const Genome& g, const std::array<float, kInputs>& x);
    // Turns what was felt since the last step (pleasure from food, water and
    // children, pain from losing health) into weight changes along the traces.
    void learn(const Genome& g, float health_share, const Config& cfg);
    // Lays down traces for the random variations just tried on each action.
    void trace(const Genome& g, const std::array<float, kOutputs>& wobble, const Config& cfg);
    void feel(float amount) { pleasure += amount; }
    float learned_amount() const;  // mean size of the learned changes
    void reset() { h.fill(0.0f); raw.fill(0.0f); }
};

}  // namespace veldt
