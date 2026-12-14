#include "veldt/brain.hpp"

#include <algorithm>
#include <cmath>

#include "veldt/config.hpp"

namespace veldt {

namespace {

// The value guess reads every sense but the per-tick random noise (v17): a
// fresh random number each tick only made the guess, and so the surprise
// that drives learning, flicker.
constexpr bool value_feature(int i) { return i != in::kNoise; }

// What a link's source holds: a sense, or a hidden neuron's state.
inline float source(const LinkGene& l, const std::array<float, kInputs>& x, const std::array<float, kMaxHidden>& h) {
    return l.s < kInputs ? x[l.s] : h[static_cast<size_t>(l.s - kInputs)];
}

}  // namespace

const std::array<float, kOutputs>& Brain::step(const Genome& g, const std::array<float, kInputs>& in) {
    x = in;
    const int nh = g.hidden;
    // Hidden neurons read the senses now and each other as they were last tick.
    std::array<float, kMaxHidden> a{};
    for (int j = 0; j < nh; ++j) a[static_cast<size_t>(j)] = g.nodes[static_cast<size_t>(j)].bias;
    for (int k = 0; k < g.n_links; ++k) {
        const LinkGene& l = g.links[static_cast<size_t>(k)];
        if (!l.to_output()) a[l.d] += l.w * source(l, in, h);
    }
    std::array<float, kMaxHidden> next{};
    for (int j = 0; j < nh; ++j) {
        // Leaky blend (v16): leak 1 is an instant neuron; small leaks hold
        // their state for seconds, a working memory.
        const float lk = g.nodes[static_cast<size_t>(j)].leak;
        next[static_cast<size_t>(j)] = (1.0f - lk) * h[static_cast<size_t>(j)] + lk * std::tanh(a[static_cast<size_t>(j)]);
    }
    h = next;

    for (int o = 0; o < kOutputs; ++o) raw[static_cast<size_t>(o)] = g.b_out[static_cast<size_t>(o)] + dw_b[static_cast<size_t>(o)];
    for (int k = 0; k < g.n_links; ++k) {
        const LinkGene& l = g.links[static_cast<size_t>(k)];
        if (l.to_output()) raw[static_cast<size_t>(l.d - kMaxHidden)] += (l.w + dw[static_cast<size_t>(k)]) * source(l, in, h);
    }
    return raw;
}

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
    for (int k = 0; k < g.n_links; ++k) {
        if (!g.links[static_cast<size_t>(k)].to_output()) continue;
        float& v = dw[static_cast<size_t>(k)];
        v = std::clamp((v + eta * m * e[static_cast<size_t>(k)]) * keep, -lim, lim);
    }
    for (int o = 0; o < kOutputs; ++o) {
        float& v = dw_b[static_cast<size_t>(o)];
        v = std::clamp((v + eta * m * e_b[static_cast<size_t>(o)]) * keep, -lim, lim);
    }
}

float trace_keep(const Genome& g, int j, const Config& cfg) {
    // Multi-timescale traces (v21): a link from a slow neuron keeps its
    // trace about as long as the neuron holds its state, so it can take
    // credit for a reward that comes seconds later. Ticks of memory: the
    // trace's 1 / (1 - learn_trace), the neuron's 1 / leak.
    const float base = 1.0f / std::max(1e-4f, 1.0f - cfg.learn_trace);
    if (cfg.trace_leak_match <= 0.0f) return cfg.learn_trace;
    const float neuron = cfg.trace_leak_match / std::max(1e-4f, g.nodes[static_cast<size_t>(j)].leak);
    const float ticks = std::clamp(neuron, base, std::max(base, cfg.trace_slowest_s * cfg.ticks_per_second));
    return 1.0f - 1.0f / ticks;
}

void Brain::trace(const Genome& g, const std::array<float, kOutputs>& wobble, const Config& cfg) {
    const float lam = cfg.learn_trace, nlam = 1.0f - lam;
    std::array<float, kMaxHidden> keep{};
    for (int j = 0; j < g.hidden; ++j) keep[static_cast<size_t>(j)] = trace_keep(g, j, cfg);
    for (int k = 0; k < g.n_links; ++k) {
        const LinkGene& l = g.links[static_cast<size_t>(k)];
        if (!l.to_output()) continue;
        const float post = wobble[static_cast<size_t>(l.d - kMaxHidden)];
        const float kp = l.s < kInputs ? lam : keep[static_cast<size_t>(l.s - kInputs)];
        float& t = e[static_cast<size_t>(k)];
        t = kp * t + (1.0f - kp) * post * source(l, x, h);
    }
    for (int o = 0; o < kOutputs; ++o) e_b[static_cast<size_t>(o)] = lam * e_b[static_cast<size_t>(o)] + nlam * wobble[static_cast<size_t>(o)];
}

void Brain::imitate(const Genome& g, int o, float amount, const Config& cfg) {
    // Watching a relative's action pay off (v21): the links into that action
    // and its drive are pushed toward doing it in the present context, as a
    // Hebbian "this context goes with this action". Normalized by the
    // context's size so the push on the output is about `amount`.
    const uint16_t target = static_cast<uint16_t>(kMaxHidden + o);
    auto counts = [&](const LinkGene& l) { return l.d == target && !(l.s < kInputs && !value_feature(l.s)); };
    float norm = 1.0f;
    for (int k = 0; k < g.n_links; ++k) {
        const LinkGene& l = g.links[static_cast<size_t>(k)];
        if (counts(l)) { const float v = source(l, x, h); norm += v * v; }
    }
    const float step = amount * g.plasticity / norm, lim = cfg.learn_max;
    for (int k = 0; k < g.n_links; ++k) {
        const LinkGene& l = g.links[static_cast<size_t>(k)];
        if (counts(l)) dw[static_cast<size_t>(k)] = std::clamp(dw[static_cast<size_t>(k)] + step * source(l, x, h), -lim, lim);
    }
    dw_b[static_cast<size_t>(o)] = std::clamp(dw_b[static_cast<size_t>(o)] + step, -lim, lim);
}

float Brain::learned_amount(const Genome& g) const {
    // Over the links into the actions and the actions' drives.
    double s = 0.0;
    int n = kOutputs;
    for (float v : dw_b) s += std::fabs(v);
    for (int k = 0; k < g.n_links; ++k) {
        if (!g.links[static_cast<size_t>(k)].to_output()) continue;
        s += std::fabs(dw[static_cast<size_t>(k)]);
        ++n;
    }
    return static_cast<float>(s / static_cast<double>(n));
}

}  // namespace veldt
