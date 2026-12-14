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

// v23 Stage 2 sizes.
constexpr int kFeatures = kMaxHidden + kInputs;  // value features: neurons, then senses
constexpr int kCriticUnits = 16;
constexpr int kReplaySlots = 16;
constexpr int kReplayLinks = 48;   // strongest action-link traces kept per moment
constexpr int kCurTargets = 8;     // body and held/worn senses predicted
constexpr int kCurIn = 40;         // predictor inputs (senses, actions, bias)

// A remembered moment for replay during rest (v23 Stage 2).
struct ReplayMoment {
    float target = 0.0f;     // r + gamma V(next) when it happened
    float m = 0.0f;          // the actor's surprise signal then
    float salience = 0.0f;   // its normalized surprise; 0 = empty slot
    int16_t uses = 0;
    int16_t n = 0;           // traces kept
    std::array<uint16_t, kReplayLinks> idx{};
    std::array<float, kReplayLinks> e{};
    std::array<float, kOutputs> e_b{};
    std::array<float, kFeatures> feat{};  // the state before (value features)
};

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

    // --- v23 Stage 2 (each part has a Config switch) ---
    float td_var = 0.0f;                  // running mean square of the surprise
    std::array<float, kFeatures> fprev{}; // value features at the last step
    // Nonlinear critic: units u = tanh(c_b + c_w f), V += c_v . u.
    uint8_t critic_ready = 0;
    std::array<float, kCriticUnits * kFeatures> c_w{};
    std::array<float, kCriticUnits * kFeatures> c_we{};
    std::array<float, kCriticUnits> c_b{}, c_be{}, c_v{}, c_ve{};
    // Slow intent units, read by the fast brain as senses in::kIntent0...
    std::array<float, kIntents> z{};
    std::array<float, kIntents> z_try{};             // exploration held this period
    std::array<float, kIntents * kInputs> iw{};      // learned drive from the senses
    std::array<float, kIntents * kInputs> ie{};      // its traces
    std::array<float, kIntents> ib{}, ibe{};         // learned resting drive and trace
    float intent_m = 0.0f;                           // surprise summed over this period
    int32_t intent_clock = 0;                        // ticks to the next slow update
    // Replay during rest.
    std::array<ReplayMoment, kReplaySlots> moments{};
    int32_t replay_clock = 0;
    int32_t replays = 0;                             // moments replayed in life
    // Curiosity: a linear predictor of the change in kCurTargets senses.
    std::array<float, kCurTargets * kCurIn> p_w{};
    std::array<float, kCurIn> p_in{};
    std::array<float, kCurTargets> p_from{}, err_fast{}, err_slow{}, cur_var{}, cur_n{};
    std::array<float, kCurTargets> err_var{};       // spread of the error, for the chance margin
    uint8_t p_ready = 0;                             // 1 first guess made, 2 warmed up
    int32_t cur_clock = 0;
    float curious = 0.0f;                            // last curiosity reward, for display

    // Runs one step. Writes raw outputs into `raw` and returns them.
    const std::array<float, kOutputs>& step(const Genome& g, const std::array<float, kInputs>& x);
    // Turns what was felt since the last step (pleasure from food, water and
    // children, pain from losing health) into weight changes along the traces.
    // Call right after step(): the surprise is measured against the value of
    // the state just entered, and the actor's traces still cover only the
    // actions already taken.
    // `resting`: the creature rested last tick (replay runs then).
    // `intrinsic`: curiosity reward (wonder()), felt like a reward but never
    // kept as a moment to replay.
    void learn(const Genome& g, float health_share, const Config& cfg, bool resting = false, float intrinsic = 0.0f);
    float value(const Genome& g, bool with_critic = true) const;  // V of the current hidden state and senses
    // Slow intent (v23 Stage 2): advances the slow units; `tries` are fresh
    // normal draws, used on the ticks the units update.
    void intend(const Genome& g, const std::array<float, kIntents>& tries, bool learn, const Config& cfg);
    // Curiosity (v23 Stage 2): call after step() with the new senses; returns
    // the reward for learning progress, to pass to learn().
    float wonder(const Config& cfg);
    // Then, once the actions are known, predicts the next change.
    void predict(const std::array<float, kOutputs>& act, const Config& cfg);
    // Lays down traces for the random variations just tried on each action.
    void trace(const Genome& g, const std::array<float, kOutputs>& wobble, const Config& cfg);
    // Social learning (v21): strengthens the links into output o (and its
    // drive) in the context of the last step, by about `amount` on the output
    // (x plasticity).
    void imitate(const Genome& g, int o, float amount, const Config& cfg);
    void feel(float amount) { pleasure += amount; }
    // Value parts on a feature vector (v23 Stage 2).
    float linear_value(const std::array<float, kFeatures>& f, const Genome& g) const;
    float critic(const std::array<float, kFeatures>& f, const Genome& g, std::array<float, kCriticUnits>* units) const;
    void replay(ReplayMoment& mo, const Genome& g, const Config& cfg);
    float learned_amount(const Genome& g) const;  // mean size of the learned changes
    void reset() { h.fill(0.0f); raw.fill(0.0f); }
};

}  // namespace veldt
