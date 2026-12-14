#pragma once
// Sparse recurrent network (v23): only the links in the genome exist. Senses
// and hidden neurons feed hidden neurons (hidden-to-hidden reads the last
// tick) and actions. On top of the evolved weights, each brain learns during
// its life: the links into the actions, and each action's resting drive,
// carry a learned change, trained by reward-modulated Hebbian learning with
// eligibility traces (see Config "Lifetime learning").

#include <array>

#include "veldt/genome.hpp"

namespace veldt {

struct Config;

// Per-tick keep of the learning trace on hidden neuron j's links (v21).
float trace_keep(const Genome& g, int j, const Config& cfg);

struct Brain {
    std::array<float, kMaxHidden> h{};    // hidden state by neuron index, carried between ticks
    std::array<float, kOutputs> raw{};    // pre-activation outputs from the last step

    // Lifetime learning, per link of the genome (same index; only links into
    // the actions change) and per action's drive.
    std::array<float, kMaxLinks> dw{};    // learned change to each link
    std::array<float, kMaxLinks> e{};     // eligibility traces
    std::array<float, kOutputs> dw_b{};   // learned change to each action's drive
    std::array<float, kOutputs> e_b{};
    std::array<float, kInputs> x{};       // senses from the last step
    float pleasure = 0.0f;                // food and water taken in since the last step
    float last_health = -1.0f;            // health share at the last step, -1 before the first
    // Learned value V(h, x): features are the hidden state then the senses.
    std::array<float, kMaxHidden + kInputs> v_w{};  // value weights
    std::array<float, kMaxHidden + kInputs> v_e{};  // value eligibility trace
    float v_prev = 0.0f;                  // V at the last step
    float delta = 0.0f;                   // last TD error (dopamine), for display

    // Runs one step. Writes raw outputs into `raw` and returns them.
    const std::array<float, kOutputs>& step(const Genome& g, const std::array<float, kInputs>& x);
    // Turns what was felt since the last step (pleasure from food, water and
    // children, pain from losing health) into weight changes along the traces.
    // Call right after step(): the surprise is measured against the value of
    // the state just entered, and the actor's traces still cover only the
    // actions already taken.
    void learn(const Genome& g, float health_share, const Config& cfg);
    float value(const Genome& g) const;  // V of the current hidden state and senses
    // Lays down traces for the random variations just tried on each action.
    void trace(const Genome& g, const std::array<float, kOutputs>& wobble, const Config& cfg);
    // Social learning (v21): strengthens the links into output o (and its
    // drive) in the context of the last step, by about `amount` on the output
    // (x plasticity).
    void imitate(const Genome& g, int o, float amount, const Config& cfg);
    void feel(float amount) { pleasure += amount; }
    float learned_amount(const Genome& g) const;  // mean size of the learned changes
    void reset() { h.fill(0.0f); raw.fill(0.0f); }
};

}  // namespace veldt
