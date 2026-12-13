#include "veldt/genome.hpp"

#include <algorithm>
#include <cmath>

namespace veldt {

namespace {

template <size_t N>
void fill_normal(std::array<float, N>& a, Rng& rng, float scale) {
    for (auto& w : a) w = rng.normal() * scale;
}

void mutate_weight(float& w, Rng& rng, const Config& cfg) {
    if (rng.chance(cfg.mut_weight_prob)) w += rng.normal() * cfg.mut_weight_sigma;
    if (rng.chance(cfg.mut_weight_reset_prob)) w = rng.normal() * 0.5f;
    w = std::clamp(w, -8.0f, 8.0f);
}

template <size_t N>
void mutate_array(std::array<float, N>& a, Rng& rng, const Config& cfg) {
    for (auto& w : a) mutate_weight(w, rng, cfg);
}

// Weights laid out [row][kInputs]: only the senses that exist mutate; the
// spare columns stay zero.
template <size_t N>
void mutate_input_rows(std::array<float, N>& a, Rng& rng, const Config& cfg) {
    for (size_t r = 0; r < N / kInputs; ++r)
        for (int i = 0; i < kUsedInputs; ++i) mutate_weight(a[r * kInputs + static_cast<size_t>(i)], rng, cfg);
}

template <size_t N>
void zero_spare_inputs(std::array<float, N>& a) {
    for (size_t r = 0; r < N / kInputs; ++r)
        for (int i = kUsedInputs; i < kInputs; ++i) a[r * kInputs + static_cast<size_t>(i)] = 0.0f;
}

float mutate_gene(float v, Rng& rng, float sigma, float lo, float hi) {
    return std::clamp(v * (1.0f + rng.normal() * sigma), lo, hi);
}

}  // namespace

Genome Genome::random(Rng& rng, int hidden_count) {
    Genome g;
    fill_normal(g.w_in, rng, 0.5f);
    fill_normal(g.w_rec, rng, 0.3f);
    fill_normal(g.b_hidden, rng, 0.3f);
    fill_normal(g.w_out, rng, 0.5f);
    fill_normal(g.w_direct, rng, 0.5f);
    fill_normal(g.b_out, rng, 0.3f);
    g.hidden = std::clamp(hidden_count, kMinHidden, kMaxHidden);
    g.size = std::clamp(1.0f + rng.normal() * 0.05f, 0.5f, 2.0f);
    g.speed = std::clamp(1.0f + rng.normal() * 0.05f, 0.4f, 2.0f);
    g.vision = std::clamp(14.0f + rng.normal() * 1.0f, 6.0f, 24.0f);
    g.hue = rng.uniform();
    for (auto& t : g.kin_tag) t = rng.normal() * 10.0f;  // unrelated to everyone
    g.coat = std::clamp(0.3f + rng.normal() * 0.05f, 0.0f, 1.5f);
    g.diet = std::clamp(0.2f + rng.normal() * 0.05f, 0.0f, 1.0f);
    // Mostly fast founders (v17): about 80% of neurons are instant (leak 1),
    // the rest log-spread slow memories from 1 s to about 30 s at 30 Hz
    // (leak 1/30 .. 1/900). A brain of half-slow neurons acted sluggishly
    // while a new world was being founded. Golden-ratio steps keep any prefix
    // of neurons (the active ones) well mixed; a little jitter on top.
    constexpr float kFastShare = 0.8f;
    const float fast = std::log(1.0f / 30.0f), slowest = std::log(1.0f / 900.0f);
    for (int j = 0; j < kMaxHidden; ++j) {
        float u = static_cast<float>(j) * 0.6180340f + rng.range(-0.05f, 0.05f);
        u -= std::floor(u);
        float leak = 1.0f;
        if (u >= kFastShare) leak = std::exp(fast + (slowest - fast) * (u - kFastShare) / (1.0f - kFastShare));
        g.leak[static_cast<size_t>(j)] = std::clamp(leak, 1.0f / 900.0f, 1.0f);
    }
    g.fov = std::clamp(2.4f * (1.0f + rng.normal() * 0.05f), 0.8f, 4.5f);
    zero_spare_inputs(g.w_in);
    zero_spare_inputs(g.w_direct);
    return g;
}

Genome Genome::cross(const Genome& a, const Genome& b, Rng& rng) {
    Genome c = a;
    for (int j = 0; j < kMaxHidden; ++j) {
        if (!rng.chance(0.5f)) continue;
        for (int i = 0; i < kInputs; ++i) c.w_in[static_cast<size_t>(j * kInputs + i)] = b.w_in[static_cast<size_t>(j * kInputs + i)];
        for (int k = 0; k < kMaxHidden; ++k) c.w_rec[static_cast<size_t>(j * kMaxHidden + k)] = b.w_rec[static_cast<size_t>(j * kMaxHidden + k)];
        c.b_hidden[static_cast<size_t>(j)] = b.b_hidden[static_cast<size_t>(j)];
        c.leak[static_cast<size_t>(j)] = b.leak[static_cast<size_t>(j)];
        for (int o = 0; o < kOutputs; ++o) c.w_out[static_cast<size_t>(o * kMaxHidden + j)] = b.w_out[static_cast<size_t>(o * kMaxHidden + j)];
    }
    for (int o = 0; o < kOutputs; ++o) {
        if (!rng.chance(0.5f)) continue;
        for (int i = 0; i < kInputs; ++i) c.w_direct[static_cast<size_t>(o * kInputs + i)] = b.w_direct[static_cast<size_t>(o * kInputs + i)];
        c.b_out[static_cast<size_t>(o)] = b.b_out[static_cast<size_t>(o)];
    }
    if (rng.chance(0.5f)) c.hidden = b.hidden;
    if (rng.chance(0.5f)) c.size = b.size;
    if (rng.chance(0.5f)) c.speed = b.speed;
    if (rng.chance(0.5f)) c.vision = b.vision;
    if (rng.chance(0.5f)) c.hue = b.hue;
    if (rng.chance(0.5f)) c.coat = b.coat;
    if (rng.chance(0.5f)) c.diet = b.diet;
    if (rng.chance(0.5f)) c.plasticity = b.plasticity;
    if (rng.chance(0.5f)) c.fov = b.fov;
    for (size_t i = 0; i < c.kin_tag.size(); ++i) c.kin_tag[i] = 0.5f * (a.kin_tag[i] + b.kin_tag[i]);
    return c;
}

Genome Genome::mutated(Rng& rng, const Config& cfg) const {
    Genome c = *this;
    mutate_input_rows(c.w_in, rng, cfg);
    mutate_array(c.w_rec, rng, cfg);
    mutate_array(c.b_hidden, rng, cfg);
    mutate_array(c.w_out, rng, cfg);
    mutate_input_rows(c.w_direct, rng, cfg);
    mutate_array(c.b_out, rng, cfg);

    if (rng.chance(cfg.mut_hidden_prob)) {
        const int delta = rng.chance(0.5f) ? 1 : -1;
        const int next = std::clamp(c.hidden + delta, kMinHidden, kMaxHidden);
        if (next > c.hidden) {
            // A newly switched-on neuron starts silent toward the outputs, so
            // growing the brain is neutral until evolution finds a use for it.
            const int j = next - 1;
            for (int o = 0; o < kOutputs; ++o) c.w_out[static_cast<size_t>(o * kMaxHidden + j)] = 0.0f;
            for (int k = 0; k < kMaxHidden; ++k) c.w_rec[static_cast<size_t>(k * kMaxHidden + j)] = 0.0f;
        }
        c.hidden = next;
    }

    c.size = mutate_gene(size, rng, cfg.mut_body_sigma, 0.5f, 2.0f);
    c.speed = mutate_gene(speed, rng, cfg.mut_body_sigma, 0.4f, 2.0f);
    c.vision = mutate_gene(vision, rng, cfg.mut_body_sigma, 6.0f, 24.0f);
    c.hue = hue + rng.normal() * 0.02f;
    c.hue -= std::floor(c.hue);
    for (auto& t : c.kin_tag) t += rng.normal() * 0.1f;
    c.coat = std::clamp(coat + rng.normal() * cfg.mut_body_sigma * 0.5f, 0.0f, 1.5f);
    c.diet = std::clamp(diet + rng.normal() * cfg.mut_body_sigma * 0.5f, 0.0f, 1.0f);
    c.plasticity = std::clamp(plasticity + rng.normal() * cfg.mut_body_sigma * 2.0f, 0.0f, 4.0f);
    // v16: time constants drift in log space (an instant neuron can slow
    // down, a slow one can speed up), and the sight cone widens or narrows.
    const float slowest = 1.0f / std::max(1.0f, cfg.leak_slowest_s * cfg.ticks_per_second);
    for (auto& l : c.leak)
        if (rng.chance(cfg.mut_weight_prob)) l = std::clamp(l * std::exp(rng.normal() * cfg.mut_leak_sigma), slowest, 1.0f);
    c.fov = mutate_gene(fov, rng, cfg.mut_body_sigma, cfg.fov_min, cfg.fov_max);
    return c;
}

float Genome::distance(const Genome& o) const {
    const int h = std::min(hidden, o.hidden);
    double sum = 0.0;
    size_t n = 0;
    auto add = [&](float a, float b) { sum += std::fabs(a - b); ++n; };
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < kUsedInputs; ++i) {
            const size_t k = static_cast<size_t>(j * kInputs + i);
            add(w_in[k], o.w_in[k]);
        }
        for (int k2 = 0; k2 < h; ++k2) {
            const size_t k = static_cast<size_t>(j * kMaxHidden + k2);
            add(w_rec[k], o.w_rec[k]);
        }
        add(b_hidden[static_cast<size_t>(j)], o.b_hidden[static_cast<size_t>(j)]);
        for (int oi = 0; oi < kOutputs; ++oi) {
            const size_t k = static_cast<size_t>(oi * kMaxHidden + j);
            add(w_out[k], o.w_out[k]);
        }
    }
    for (int oi = 0; oi < kOutputs; ++oi)
        for (int i = 0; i < kUsedInputs; ++i) {
            const size_t k = static_cast<size_t>(oi * kInputs + i);
            add(w_direct[k], o.w_direct[k]);
        }
    for (size_t k = 0; k < b_out.size(); ++k) add(b_out[k], o.b_out[k]);
    add(static_cast<float>(hidden) * 0.1f, static_cast<float>(o.hidden) * 0.1f);
    add(size, o.size);
    add(speed, o.speed);
    add(vision * 0.1f, o.vision * 0.1f);
    add(coat, o.coat);
    add(diet, o.diet);
    add(plasticity * 0.25f, o.plasticity * 0.25f);
    add(fov * 0.25f, o.fov * 0.25f);
    return n ? static_cast<float>(sum / static_cast<double>(n)) : 0.0f;
}

float Genome::kinship(const Genome& o) const {
    float d2 = 0.0f;
    for (size_t i = 0; i < kin_tag.size(); ++i) d2 += (kin_tag[i] - o.kin_tag[i]) * (kin_tag[i] - o.kin_tag[i]);
    return std::exp(-d2 / (2.0f * 0.35f * 0.35f));
}

}  // namespace veldt
