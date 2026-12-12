#include "veldt/brain.hpp"

#include <algorithm>
#include <cmath>

#include "veldt/config.hpp"

namespace veldt {

const std::array<float, kOutputs>& Brain::step(const Genome& g, const std::array<float, kInputs>& in) {
    x = in;
    const int nh = g.hidden;
    std::array<float, kMaxHidden> next{};
    for (int j = 0; j < nh; ++j) {
        float a = g.b_hidden[static_cast<size_t>(j)];
        const float* wi = &g.w_in[static_cast<size_t>(j * kInputs)];
        for (int i = 0; i < kUsedInputs; ++i) a += wi[i] * in[static_cast<size_t>(i)];
        const float* wr = &g.w_rec[static_cast<size_t>(j * kMaxHidden)];
        for (int k = 0; k < nh; ++k) a += wr[k] * h[static_cast<size_t>(k)];
        next[static_cast<size_t>(j)] = std::tanh(a);
    }
    h = next;

    for (int o = 0; o < kOutputs; ++o) {
        float a = g.b_out[static_cast<size_t>(o)];
        const size_t ro = static_cast<size_t>(o * kMaxHidden), rd = static_cast<size_t>(o * kInputs);
        for (int j = 0; j < nh; ++j) a += (g.w_out[ro + j] + dw_out[ro + j]) * h[static_cast<size_t>(j)];
        for (int i = 0; i < kUsedInputs; ++i) a += (g.w_direct[rd + i] + dw_direct[rd + i]) * in[static_cast<size_t>(i)];
        raw[static_cast<size_t>(o)] = a;
    }
    return raw;
}

void Brain::learn(const Genome& g, float health, const Config& cfg) {
    // Reward: what was taken in, minus twice the health lost, compared with
    // the usual amount. Moving costs energy too, but that is not felt here:
    // otherwise learners quickly learn to stand still.
    const float hurt = last_health < 0.0f ? 0.0f : std::min(0.0f, health - last_health);
    last_health = health;
    const float r = pleasure + 2.0f * hurt;
    pleasure = 0.0f;
    const float m = std::tanh((r - reward_base) * cfg.learn_gain);
    reward_base += 0.01f * (r - reward_base);
    const float eta = cfg.learn_rate * g.plasticity / cfg.ticks_per_second;
    const float keep = 1.0f - cfg.learn_forget;
    const float lim = cfg.learn_max;
    const int nh = g.hidden;
    for (int o = 0; o < kOutputs; ++o) {
        const size_t ro = static_cast<size_t>(o * kMaxHidden), rd = static_cast<size_t>(o * kInputs);
        for (int j = 0; j < nh; ++j) dw_out[ro + j] = std::clamp((dw_out[ro + j] + eta * m * e_out[ro + j]) * keep, -lim, lim);
        for (int i = 0; i < kUsedInputs; ++i)
            dw_direct[rd + i] = std::clamp((dw_direct[rd + i] + eta * m * e_direct[rd + i]) * keep, -lim, lim);
    }
}

void Brain::trace(const Genome& g, const std::array<float, kOutputs>& wobble, const Config& cfg) {
    const float lam = cfg.learn_trace, nlam = 1.0f - lam;
    const int nh = g.hidden;
    for (int o = 0; o < kOutputs; ++o) {
        const float post = wobble[static_cast<size_t>(o)];
        const size_t ro = static_cast<size_t>(o * kMaxHidden), rd = static_cast<size_t>(o * kInputs);
        for (int j = 0; j < nh; ++j) e_out[ro + j] = lam * e_out[ro + j] + nlam * post * h[static_cast<size_t>(j)];
        for (int i = 0; i < kUsedInputs; ++i) e_direct[rd + i] = lam * e_direct[rd + i] + nlam * post * x[static_cast<size_t>(i)];
    }
}

float Brain::learned_amount() const {
    double s = 0.0;
    for (float v : dw_out) s += std::fabs(v);
    for (float v : dw_direct) s += std::fabs(v);
    return static_cast<float>(s / static_cast<double>(dw_out.size() + dw_direct.size()));
}

}  // namespace veldt
