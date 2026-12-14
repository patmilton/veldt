#include "veldt/wolf.hpp"

#include <algorithm>
#include <cmath>

namespace veldt {

namespace {

template <size_t N>
void fill_normal(std::array<float, N>& a, Rng& rng, float scale) {
    for (auto& w : a) w = rng.normal() * scale;
}

void mutate_one(float& w, Rng& rng, float prob, float sigma, float reset_prob) {
    if (rng.chance(prob)) w += rng.normal() * sigma;
    if (rng.chance(reset_prob)) w = rng.normal() * 0.5f;
    w = std::clamp(w, -8.0f, 8.0f);
}

template <size_t N>
void mutate(std::array<float, N>& a, Rng& rng, float prob, float sigma, float reset_prob) {
    for (auto& w : a) mutate_one(w, rng, prob, sigma, reset_prob);
}

// [row][kWolfInputs] arrays: only senses in use mutate; spare columns stay zero.
template <size_t N>
void mutate_inputs(std::array<float, N>& a, Rng& rng, float prob, float sigma, float reset_prob) {
    for (size_t r = 0; r < N / kWolfInputs; ++r)
        for (int i = 0; i < kWolfUsedInputs; ++i) mutate_one(a[r * kWolfInputs + static_cast<size_t>(i)], rng, prob, sigma, reset_prob);
}

template <size_t N>
void zero_spare(std::array<float, N>& a) {
    for (size_t r = 0; r < N / kWolfInputs; ++r)
        for (int i = kWolfUsedInputs; i < kWolfInputs; ++i) a[r * kWolfInputs + static_cast<size_t>(i)] = 0.0f;
}

}  // namespace

WolfGenome WolfGenome::random(Rng& rng) {
    WolfGenome g;
    fill_normal(g.w_in, rng, 0.6f);
    fill_normal(g.w_rec, rng, 0.3f);
    fill_normal(g.b_hidden, rng, 0.3f);
    fill_normal(g.w_out, rng, 0.6f);
    fill_normal(g.w_direct, rng, 0.8f);
    fill_normal(g.b_out, rng, 0.3f);
    zero_spare(g.w_in);
    zero_spare(g.w_direct);
    return g;
}

WolfGenome WolfGenome::instinct(Rng& rng) {
    WolfGenome g;
    fill_normal(g.w_in, rng, 0.3f);
    fill_normal(g.w_rec, rng, 0.2f);
    fill_normal(g.b_hidden, rng, 0.2f);
    fill_normal(g.w_out, rng, 0.2f);
    fill_normal(g.w_direct, rng, 0.25f);
    fill_normal(g.b_out, rng, 0.2f);
    auto direct = [&](int o, int i) -> float& { return g.w_direct[static_cast<size_t>(o * kWolfInputs + i)]; };
    // Sector 0 is the far right of the view, sector 4 the far left; a
    // positive turn turns left.
    const float steer[kWolfSectors] = {-2.0f, -1.0f, 0.0f, 1.0f, 2.0f};
    for (int s = 0; s < kWolfSectors; ++s) {
        direct(wout::kTurn, win::kPreySector0 + s) += steer[s];
        direct(wout::kThrust, win::kPreySector0 + s) += 0.6f;
    }
    g.b_out[wout::kThrust] += 0.5f;
    direct(wout::kBite, win::kPreySector0 + 2) += 5.0f;
    direct(wout::kBite, win::kPreySector0 + 1) += 2.0f;
    direct(wout::kBite, win::kPreySector0 + 3) += 2.0f;
    g.b_out[wout::kBite] -= 3.0f;
    add_scent_instinct(g);
    add_fire_instinct(g);
    add_hearing_instinct(g);
    add_home_instinct(g);
    zero_spare(g.w_in);
    zero_spare(g.w_direct);
    return g;
}

void WolfGenome::add_scent_instinct(WolfGenome& g) {
    // Follow the scent when nothing is in sight, and veer off walls.
    auto direct = [&](int o, int i) -> float& { return g.w_direct[static_cast<size_t>(o * kWolfInputs + i)]; };
    direct(wout::kTurn, win::kScentLeft) += 3.0f;
    direct(wout::kTurn, win::kScentRight) -= 3.0f;
    direct(wout::kTurn, win::kWall) += 2.0f;
}

void WolfGenome::add_fire_instinct(WolfGenome& g) {
    // Like real wolves, new wolves shy away from the heat of a fire: turn
    // away from the hotter side, and hold back when it is hot all round.
    auto direct = [&](int o, int i) -> float& { return g.w_direct[static_cast<size_t>(o * kWolfInputs + i)]; };
    direct(wout::kTurn, win::kHeatLeft) -= 4.0f;
    direct(wout::kTurn, win::kHeatRight) += 4.0f;
    direct(wout::kThrust, win::kHeatLeft) -= 0.5f;
    direct(wout::kThrust, win::kHeatRight) -= 0.5f;
}

void WolfGenome::add_home_instinct(WolfGenome& g) {
    auto direct = [&](int o, int i) -> float& { return g.w_direct[static_cast<size_t>(o * kWolfInputs + i)]; };
    direct(wout::kTurn, win::kHomeLeft) += 1.2f;
    direct(wout::kTurn, win::kHomeRight) -= 1.2f;
}

void WolfGenome::add_hearing_instinct(WolfGenome& g) {
    // A small pull toward the side a call came from, and a little more pace
    // (v17). Weaker than scent: a call is a hint of prey, not a trail.
    auto direct = [&](int o, int i) -> float& { return g.w_direct[static_cast<size_t>(o * kWolfInputs + i)]; };
    direct(wout::kTurn, win::kHearLeft) += 2.5f;
    direct(wout::kTurn, win::kHearRight) -= 2.5f;
    direct(wout::kThrust, win::kHearLeft) += 0.3f;
    direct(wout::kThrust, win::kHearRight) += 0.3f;
}

WolfGenome WolfGenome::mutated(Rng& rng, const Config& cfg) const {
    // Guardrail: wolves mutate more gently than creatures.
    const float s = cfg.wolf_mutation_scale;
    const float p = cfg.mut_weight_prob, sigma = cfg.mut_weight_sigma * s, reset = cfg.mut_weight_reset_prob * s;
    WolfGenome c = *this;
    mutate_inputs(c.w_in, rng, p, sigma, reset);
    mutate(c.w_rec, rng, p, sigma, reset);
    mutate(c.b_hidden, rng, p, sigma, reset);
    mutate(c.w_out, rng, p, sigma, reset);
    mutate_inputs(c.w_direct, rng, p, sigma, reset);
    mutate(c.b_out, rng, p, sigma, reset);
    return c;
}

const std::array<float, kWolfOutputs>& WolfBrain::step(const WolfGenome& g, const std::array<float, kWolfInputs>& x) {
    std::array<float, kWolfHidden> next{};
    for (int j = 0; j < kWolfHidden; ++j) {
        float a = g.b_hidden[static_cast<size_t>(j)];
        for (int i = 0; i < kWolfUsedInputs; ++i) a += g.w_in[static_cast<size_t>(j * kWolfInputs + i)] * x[static_cast<size_t>(i)];
        for (int k = 0; k < kWolfHidden; ++k) a += g.w_rec[static_cast<size_t>(j * kWolfHidden + k)] * h[static_cast<size_t>(k)];
        next[static_cast<size_t>(j)] = std::tanh(a);
    }
    h = next;
    for (int o = 0; o < kWolfOutputs; ++o) {
        float a = g.b_out[static_cast<size_t>(o)];
        for (int j = 0; j < kWolfHidden; ++j) a += g.w_out[static_cast<size_t>(o * kWolfHidden + j)] * h[static_cast<size_t>(j)];
        for (int i = 0; i < kWolfUsedInputs; ++i) a += g.w_direct[static_cast<size_t>(o * kWolfInputs + i)] * x[static_cast<size_t>(i)];
        raw[static_cast<size_t>(o)] = a;
    }
    return raw;
}

}  // namespace veldt
