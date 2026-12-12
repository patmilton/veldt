#include "veldt/brain.hpp"

#include <cmath>

namespace veldt {

const std::array<float, kOutputs>& Brain::step(const Genome& g, const std::array<float, kInputs>& x) {
    const int nh = g.hidden;
    std::array<float, kMaxHidden> next{};
    for (int j = 0; j < nh; ++j) {
        float a = g.b_hidden[static_cast<size_t>(j)];
        const float* wi = &g.w_in[static_cast<size_t>(j * kInputs)];
        for (int i = 0; i < kUsedInputs; ++i) a += wi[i] * x[static_cast<size_t>(i)];
        const float* wr = &g.w_rec[static_cast<size_t>(j * kMaxHidden)];
        for (int k = 0; k < nh; ++k) a += wr[k] * h[static_cast<size_t>(k)];
        next[static_cast<size_t>(j)] = std::tanh(a);
    }
    h = next;

    for (int o = 0; o < kOutputs; ++o) {
        float a = g.b_out[static_cast<size_t>(o)];
        const float* wo = &g.w_out[static_cast<size_t>(o * kMaxHidden)];
        for (int j = 0; j < nh; ++j) a += wo[j] * h[static_cast<size_t>(j)];
        const float* wd = &g.w_direct[static_cast<size_t>(o * kInputs)];
        for (int i = 0; i < kUsedInputs; ++i) a += wd[i] * x[static_cast<size_t>(i)];
        raw[static_cast<size_t>(o)] = a;
    }
    return raw;
}

}  // namespace veldt
