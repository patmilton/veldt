#include "veldt/genome.hpp"

#include <algorithm>
#include <cmath>

namespace veldt {

namespace {

template <size_t N>
void fill_normal(std::array<float, N>& a, Rng& rng, float scale) {
    for (auto& w : a) w = rng.normal() * scale;
}

template <size_t N>
void mutate_array(std::array<float, N>& a, Rng& rng, const Config& cfg) {
    for (auto& w : a) {
        if (rng.chance(cfg.mut_weight_prob)) w += rng.normal() * cfg.mut_weight_sigma;
        if (rng.chance(cfg.mut_weight_reset_prob)) w = rng.normal() * 0.5f;
        w = std::clamp(w, -8.0f, 8.0f);
    }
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
    return g;
}

Genome Genome::mutated(Rng& rng, const Config& cfg) const {
    Genome c = *this;
    mutate_array(c.w_in, rng, cfg);
    mutate_array(c.w_rec, rng, cfg);
    mutate_array(c.b_hidden, rng, cfg);
    mutate_array(c.w_out, rng, cfg);
    mutate_array(c.w_direct, rng, cfg);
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
    return c;
}

float Genome::distance(const Genome& o) const {
    const int h = std::min(hidden, o.hidden);
    double sum = 0.0;
    size_t n = 0;
    auto add = [&](float a, float b) { sum += std::fabs(a - b); ++n; };
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < kInputs; ++i) {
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
    for (size_t k = 0; k < w_direct.size(); ++k) add(w_direct[k], o.w_direct[k]);
    for (size_t k = 0; k < b_out.size(); ++k) add(b_out[k], o.b_out[k]);
    add(static_cast<float>(hidden) * 0.1f, static_cast<float>(o.hidden) * 0.1f);
    add(size, o.size);
    add(speed, o.speed);
    add(vision * 0.1f, o.vision * 0.1f);
    return n ? static_cast<float>(sum / static_cast<double>(n)) : 0.0f;
}

}  // namespace veldt
