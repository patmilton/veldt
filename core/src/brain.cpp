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
        // Leaky blend (v16): leak 1 is the old instant neuron; small leaks
        // hold their state for seconds, a working memory.
        const float l = g.leak[static_cast<size_t>(j)];
        next[static_cast<size_t>(j)] = (1.0f - l) * h[static_cast<size_t>(j)] + l * std::tanh(a);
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

namespace {
// The value guess reads every sense but the per-tick random noise (v17): a
// fresh random number each tick only made the guess, and so the surprise
// that drives learning, flicker.
constexpr bool value_feature(int i) { return i != in::kNoise; }
}  // namespace

float Brain::value(const Genome& g) const {
    const int nh = g.hidden;
    float v = 0.0f;
    for (int j = 0; j < nh; ++j) v += v_w[static_cast<size_t>(j)] * h[static_cast<size_t>(j)];
    for (int i = 0; i < kUsedInputs; ++i)
        if (value_feature(i)) v += v_w[static_cast<size_t>(kMaxHidden + i)] * x[static_cast<size_t>(i)];
    return v;
}

void Brain::learn(const Genome& g, float health, const Config& cfg) {
    // Reward: what was taken in, minus twice the health lost. Moving costs
    // energy too, but that is not felt here: otherwise learners quickly
    // learn to stand still.
    const float hurt = last_health < 0.0f ? 0.0f : std::min(0.0f, health - last_health);
    last_health = health;
    const float r = pleasure + 2.0f * hurt;
    pleasure = 0.0f;

    // Surprise (TD error) against the learned value of the state just
    // entered: better than expected is positive, worse is negative.
    const float vmax = cfg.value_max;
    const float v_now = std::clamp(value(g), -vmax, vmax);
    float d = r + cfg.value_gamma * v_now - v_prev;
    if (!std::isfinite(d)) {  // never let a bad number spread
        v_w.fill(0.0f);
        v_e.fill(0.0f);
        v_prev = 0.0f;
        d = 0.0f;
    }
    delta = d;

    // Value: move along the trace of recently visited states. Like the
    // actor's links, the value weights fade gently (learn_forget, v17) so
    // a guess learned in one season does not stick forever.
    const int nh = g.hidden;
    const float vstep = cfg.value_rate * d, wlim = cfg.value_w_max;
    const float vkeep = 1.0f - cfg.learn_forget;
    for (int j = 0; j < nh; ++j) {
        float& w = v_w[static_cast<size_t>(j)];
        w = std::clamp((w + vstep * v_e[static_cast<size_t>(j)]) * vkeep, -wlim, wlim);
    }
    for (int i = 0; i < kUsedInputs; ++i) {
        if (!value_feature(i)) continue;
        float& w = v_w[static_cast<size_t>(kMaxHidden + i)];
        w = std::clamp((w + vstep * v_e[static_cast<size_t>(kMaxHidden + i)]) * vkeep, -wlim, wlim);
    }
    // Lay this state into the trace, normalized by its size so the step is
    // stable however many neurons and senses are active.
    float norm = 1.0f;
    for (int j = 0; j < nh; ++j) norm += h[static_cast<size_t>(j)] * h[static_cast<size_t>(j)];
    for (int i = 0; i < kUsedInputs; ++i)
        if (value_feature(i)) norm += x[static_cast<size_t>(i)] * x[static_cast<size_t>(i)];
    const float decay = cfg.value_gamma * cfg.value_lambda, inv = 1.0f / norm;
    for (int j = 0; j < nh; ++j) v_e[static_cast<size_t>(j)] = decay * v_e[static_cast<size_t>(j)] + inv * h[static_cast<size_t>(j)];
    for (int i = 0; i < kUsedInputs; ++i) {
        if (!value_feature(i)) continue;
        const size_t k = static_cast<size_t>(kMaxHidden + i);
        v_e[k] = decay * v_e[k] + inv * x[static_cast<size_t>(i)];
    }
    v_prev = std::clamp(value(g), -vmax, vmax);
    if (!std::isfinite(v_prev)) v_prev = 0.0f;

    // Actor: the surprise gates the Hebbian change along the action traces.
    const float m = std::tanh(d * cfg.learn_gain);
    const float eta = cfg.learn_rate * g.plasticity / cfg.ticks_per_second;
    const float keep = 1.0f - cfg.learn_forget;
    const float lim = cfg.learn_max;
    for (int o = 0; o < kOutputs; ++o) {
        const size_t ro = static_cast<size_t>(o * kMaxHidden), rd = static_cast<size_t>(o * kInputs);
        for (int j = 0; j < nh; ++j) dw_out[ro + j] = std::clamp((dw_out[ro + j] + eta * m * e_out[ro + j]) * keep, -lim, lim);
        for (int i = 0; i < kUsedInputs; ++i)
            dw_direct[rd + i] = std::clamp((dw_direct[rd + i] + eta * m * e_direct[rd + i]) * keep, -lim, lim);
    }
}

float trace_keep(const Genome& g, int j, const Config& cfg) {
    // Multi-timescale traces (v21): a link from a slow neuron keeps its
    // trace about as long as the neuron holds its state, so it can take
    // credit for a reward that comes seconds later. Ticks of memory: the
    // trace's 1 / (1 - learn_trace), the neuron's 1 / leak.
    const float base = 1.0f / std::max(1e-4f, 1.0f - cfg.learn_trace);
    if (cfg.trace_leak_match <= 0.0f) return cfg.learn_trace;
    const float neuron = cfg.trace_leak_match / std::max(1e-4f, g.leak[static_cast<size_t>(j)]);
    const float ticks = std::clamp(neuron, base, std::max(base, cfg.trace_slowest_s * cfg.ticks_per_second));
    return 1.0f - 1.0f / ticks;
}

void Brain::trace(const Genome& g, const std::array<float, kOutputs>& wobble, const Config& cfg) {
    const float lam = cfg.learn_trace, nlam = 1.0f - lam;
    const int nh = g.hidden;
    std::array<float, kMaxHidden> keep{};
    for (int j = 0; j < nh; ++j) keep[static_cast<size_t>(j)] = trace_keep(g, j, cfg);
    for (int o = 0; o < kOutputs; ++o) {
        const float post = wobble[static_cast<size_t>(o)];
        const size_t ro = static_cast<size_t>(o * kMaxHidden), rd = static_cast<size_t>(o * kInputs);
        for (int j = 0; j < nh; ++j) {
            const float k = keep[static_cast<size_t>(j)];
            e_out[ro + j] = k * e_out[ro + j] + (1.0f - k) * post * h[static_cast<size_t>(j)];
        }
        for (int i = 0; i < kUsedInputs; ++i) e_direct[rd + i] = lam * e_direct[rd + i] + nlam * post * x[static_cast<size_t>(i)];
    }
}

void Brain::imitate(const Genome& g, int o, float amount, const Config& cfg) {
    // Watching a relative's action pay off (v21): the links into that action
    // are pushed toward doing it in the present context, as a Hebbian
    // "this context goes with this action". Normalized by the context's size
    // so the push on the output is about `amount` whatever is active.
    const int nh = g.hidden;
    float norm = 1.0f;
    for (int j = 0; j < nh; ++j) norm += h[static_cast<size_t>(j)] * h[static_cast<size_t>(j)];
    for (int i = 0; i < kUsedInputs; ++i)
        if (value_feature(i)) norm += x[static_cast<size_t>(i)] * x[static_cast<size_t>(i)];
    const float step = amount * g.plasticity / norm, lim = cfg.learn_max;
    const size_t ro = static_cast<size_t>(o * kMaxHidden), rd = static_cast<size_t>(o * kInputs);
    for (int j = 0; j < nh; ++j) dw_out[ro + j] = std::clamp(dw_out[ro + j] + step * h[static_cast<size_t>(j)], -lim, lim);
    for (int i = 0; i < kUsedInputs; ++i)
        if (value_feature(i)) dw_direct[rd + i] = std::clamp(dw_direct[rd + i] + step * x[static_cast<size_t>(i)], -lim, lim);
}

float Brain::learned_amount() const {
    // Over the sense columns that exist (kUsedInputs), not the spare zero
    // ones, so worlds with different sense counts compare fairly (v18).
    double s = 0.0;
    for (float v : dw_out) s += std::fabs(v);
    for (int o = 0; o < kOutputs; ++o)
        for (int i = 0; i < kUsedInputs; ++i) s += std::fabs(dw_direct[static_cast<size_t>(o * kInputs + i)]);
    return static_cast<float>(s / static_cast<double>(dw_out.size() + static_cast<size_t>(kOutputs * kUsedInputs)));
}

}  // namespace veldt
