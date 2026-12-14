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

// Value features: neurons 0..nh-1, then the senses (not the noise).
void features_of(const Genome& g, const std::array<float, kMaxHidden>& h, const std::array<float, kInputs>& x,
                 std::array<float, kFeatures>& f) {
    f.fill(0.0f);
    for (int j = 0; j < g.hidden; ++j) f[static_cast<size_t>(j)] = h[static_cast<size_t>(j)];
    for (int i = 0; i < kUsedInputs; ++i)
        if (value_feature(i)) f[static_cast<size_t>(kMaxHidden + i)] = x[static_cast<size_t>(i)];
}

// Calls fn(k) for every feature index that can be non-zero (the noise
// sense is always zero in the features, so it needs no skipping: plain
// ranges let the compiler vectorize).
template <class F>
inline void each_feature(const Genome& g, F&& fn) {
    for (int j = 0; j < g.hidden; ++j) fn(j);
    for (int i = kMaxHidden; i < kMaxHidden + kUsedInputs; ++i) fn(i);
}

// A fixed pseudo-random number in [-1, 1] for critic unit k, feature i: the
// same starting weights in every brain (no draw from the world's stream).
inline float fixed_noise(uint32_t k, uint32_t i) {
    uint32_t v = k * 0x9E3779B1u ^ (i + 0x7F4A7C15u) * 0x85EBCA77u;
    v ^= v >> 16; v *= 0x7FEB352Du; v ^= v >> 15; v *= 0x846CA68Bu; v ^= v >> 16;
    return static_cast<float>(v) / 2147483648.0f - 1.0f;
}

// The senses whose change curiosity predicts, and what it predicts from.
constexpr std::array<int, kCurTargets> kCurTarget = {in::kEnergy, in::kThirst, in::kBodyTemp, in::kHealth,
                                                     in::kHeldHardness, in::kHeldEdible, in::kHeldLength, in::kWornInsulation};
constexpr std::array<int, 21> kCurContext = {in::kStamina, in::kHardLeft, in::kHardRight, in::kLongLeft, in::kLongRight,
                                             in::kEdibleObjLeft, in::kEdibleObjRight, in::kSoftLeft, in::kSoftRight,
                                             in::kObjectSector0, in::kObjectSector0 + 1, in::kObjectSector0 + 2,
                                             in::kObjectSector0 + 3, in::kObjectSector0 + 4, in::kInWater, in::kWaterLeft,
                                             in::kWaterRight, in::kRadiantHeat, in::kAmbientTemp, in::kHeldHeat,
                                             in::kHeldInsulation};
static_assert(kCurTargets + 21 + kOutputs + 1 == kCurIn);

}  // namespace

float Brain::critic(const std::array<float, kFeatures>& f, const Genome& g, std::array<float, kCriticUnits>* units) const {
    if (!critic_ready) {
        if (units) units->fill(0.0f);
        return 0.0f;
    }
    float v = 0.0f;
    for (int k = 0; k < kCriticUnits; ++k) {
        const float* w = c_w.data() + static_cast<size_t>(k) * kFeatures;
        float a = c_b[static_cast<size_t>(k)];
        each_feature(g, [&](int i) { a += w[i] * f[static_cast<size_t>(i)]; });
        const float u = std::tanh(a);
        if (units) (*units)[static_cast<size_t>(k)] = u;
        v += c_v[static_cast<size_t>(k)] * u;
    }
    return v;
}

float Brain::linear_value(const std::array<float, kFeatures>& f, const Genome& g) const {
    float v = 0.0f;
    each_feature(g, [&](int i) { v += v_w[static_cast<size_t>(i)] * f[static_cast<size_t>(i)]; });
    return v;
}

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

float Brain::value(const Genome& g, bool with_critic) const {
    std::array<float, kFeatures> f;
    features_of(g, h, x, f);
    return linear_value(f, g) + (with_critic ? critic(f, g, nullptr) : 0.0f);
}

void Brain::learn(const Genome& g, float health, const Config& cfg, bool resting, float intrinsic) {
    // Reward: what was taken in, minus twice the health lost. Moving costs
    // energy too, but that is not felt here: otherwise learners quickly
    // learn to stand still.
    const float hurt = last_health < 0.0f ? 0.0f : std::min(0.0f, health - last_health);
    last_health = health;
    const float real = pleasure + 2.0f * hurt;  // food, water, children, warmth, pain
    const float r = real + intrinsic;            // plus curiosity
    pleasure = 0.0f;

    if (cfg.nonlinear_critic && !critic_ready) {
        // Small fixed starting weights; the output weights start at zero, so
        // the critic adds nothing until it has learned something.
        for (int k = 0; k < kCriticUnits; ++k)
            for (int i = 0; i < kFeatures; ++i)
                c_w[static_cast<size_t>(k * kFeatures + i)] = cfg.critic_init * fixed_noise(static_cast<uint32_t>(k), static_cast<uint32_t>(i));
        critic_ready = 1;
    }
    const bool use_critic = cfg.nonlinear_critic && critic_ready;

    // Surprise (TD error) against the learned value of the state just
    // entered: better than expected is positive, worse is negative.
    std::array<float, kFeatures> f;
    features_of(g, h, x, f);
    std::array<float, kCriticUnits> u{};
    const float vmax = cfg.value_max;
    const float v_now = std::clamp(linear_value(f, g) + (use_critic ? critic(f, g, &u) : 0.0f), -vmax, vmax);
    float d = r + cfg.value_gamma * v_now - v_prev;
    if (!std::isfinite(d)) {  // never let a bad number spread
        v_w.fill(0.0f);
        v_e.fill(0.0f);
        c_v.fill(0.0f);
        c_ve.fill(0.0f);
        c_we.fill(0.0f);
        c_be.fill(0.0f);
        critic_ready = 0;
        td_var = 0.0f;
        v_prev = 0.0f;
        d = 0.0f;
    }
    delta = d;

    // The running size of the surprise (normalized TD, replay salience).
    if (cfg.normalized_td || cfg.rest_replay) {
        const float a = 1.0f / std::max(1.0f, cfg.td_norm_tau_s * cfg.ticks_per_second);
        td_var += a * (d * d - td_var);
    }
    const float scale = std::sqrt(std::max(0.0f, td_var)) + cfg.td_norm_floor;

    // Value: move along the trace of recently visited states. Like the
    // actor's links, the value weights fade gently (learn_forget, v17) so
    // a guess learned in one season does not stick forever.
    const float vstep = cfg.value_rate * d, wlim = cfg.value_w_max;
    const float vkeep = 1.0f - cfg.learn_forget;
    each_feature(g, [&](int i) {
        float& w = v_w[static_cast<size_t>(i)];
        w = std::clamp((w + vstep * v_e[static_cast<size_t>(i)]) * vkeep, -wlim, wlim);
    });
    // Lay this state into the trace, normalized by its size so the step is
    // stable however many neurons and senses are active.
    float norm = 1.0f;
    each_feature(g, [&](int i) { norm += f[static_cast<size_t>(i)] * f[static_cast<size_t>(i)]; });
    const float decay = cfg.value_gamma * cfg.value_lambda, inv = 1.0f / norm;
    each_feature(g, [&](int i) { v_e[static_cast<size_t>(i)] = decay * v_e[static_cast<size_t>(i)] + inv * f[static_cast<size_t>(i)]; });
    if (use_critic) {
        // Step along the old traces, then lay in this state's gradient (one
        // pass per unit). The critic's part of the next baseline is taken
        // from this tick's units, before the step (saves a second pass).
        const float cstep = cfg.critic_rate * d;
        for (int k = 0; k < kCriticUnits; ++k) {
            const size_t kk = static_cast<size_t>(k);
            const float uk = u[kk], gk = c_v[kk] * (1.0f - uk * uk);
            c_v[kk] = std::clamp((c_v[kk] + cstep * c_ve[kk]) * vkeep, -wlim, wlim);
            c_b[kk] = std::clamp(c_b[kk] + cstep * c_be[kk], -wlim, wlim);
            c_ve[kk] = decay * c_ve[kk] + inv * uk;
            c_be[kk] = decay * c_be[kk] + inv * gk;
            float* w = c_w.data() + kk * kFeatures;
            float* t = c_we.data() + kk * kFeatures;
            const float ig = inv * gk;
            each_feature(g, [&](int i) {
                w[i] = std::clamp(w[i] + cstep * t[i], -wlim, wlim);
                t[i] = decay * t[i] + ig * f[static_cast<size_t>(i)];
            });
        }
    }
    float v_crit = 0.0f;
    if (use_critic)
        for (int k = 0; k < kCriticUnits; ++k) v_crit += c_v[static_cast<size_t>(k)] * u[static_cast<size_t>(k)];
    v_prev = std::clamp(linear_value(f, g) + v_crit, -vmax, vmax);
    if (!std::isfinite(v_prev)) v_prev = 0.0f;

    // Actor: the surprise gates the Hebbian change along the action traces.
    // Normalized (Stage 2): the surprise in units of its own running size.
    const float m = cfg.normalized_td ? std::clamp(d / scale, -cfg.td_norm_clip, cfg.td_norm_clip) : std::tanh(d * cfg.learn_gain);
    const float eta = cfg.learn_rate * g.plasticity / cfg.ticks_per_second;
    const float keep = 1.0f - cfg.learn_forget;
    const float lim = cfg.normalized_td ? cfg.td_norm_learn_max : cfg.learn_max;
    for (int k = 0; k < g.n_links; ++k) {
        if (!g.links[static_cast<size_t>(k)].to_output()) continue;
        float& v = dw[static_cast<size_t>(k)];
        v = std::clamp((v + eta * m * e[static_cast<size_t>(k)]) * keep, -lim, lim);
    }
    for (int o = 0; o < kOutputs; ++o) {
        float& v = dw_b[static_cast<size_t>(o)];
        v = std::clamp((v + eta * m * e_b[static_cast<size_t>(o)]) * keep, -lim, lim);
    }
    intent_m += m;

    // Replay (Stage 2): keep a moment of real reward or hurt that came as a
    // large surprise, with the state before it and the traces that led to it.
    if (cfg.rest_replay) {
        const float sal = std::fabs(d) / scale;
        if (real != 0.0f && sal > cfg.replay_threshold) {
            int slot = 0;
            for (int k = 1; k < kReplaySlots; ++k)
                if (moments[static_cast<size_t>(k)].salience < moments[static_cast<size_t>(slot)].salience) slot = k;
            ReplayMoment& mo = moments[static_cast<size_t>(slot)];
            if (sal > mo.salience) {
                mo = ReplayMoment{};
                mo.target = r + cfg.value_gamma * v_now;
                mo.m = m;
                mo.salience = sal;
                mo.uses = static_cast<int16_t>(std::max(1, cfg.replay_uses));
                mo.e_b = e_b;
                mo.feat = fprev;
                // The strongest traces into the actions.
                for (int k = 0; k < g.n_links; ++k) {
                    if (!g.links[static_cast<size_t>(k)].to_output()) continue;
                    const float t = e[static_cast<size_t>(k)];
                    if (t == 0.0f) continue;
                    int at = mo.n;
                    if (mo.n == kReplayLinks) {
                        at = 0;
                        for (int q = 1; q < kReplayLinks; ++q)
                            if (std::fabs(mo.e[static_cast<size_t>(q)]) < std::fabs(mo.e[static_cast<size_t>(at)])) at = q;
                        if (std::fabs(t) <= std::fabs(mo.e[static_cast<size_t>(at)])) continue;
                    } else {
                        ++mo.n;
                    }
                    mo.idx[static_cast<size_t>(at)] = static_cast<uint16_t>(k);
                    mo.e[static_cast<size_t>(at)] = t;
                }
            }
        }
        if (resting && --replay_clock <= 0) {
            replay_clock = std::max(1, static_cast<int>(std::lround(cfg.replay_period_s * cfg.ticks_per_second)));
            int best = -1;
            for (int k = 0; k < kReplaySlots; ++k) {
                const ReplayMoment& mo = moments[static_cast<size_t>(k)];
                if (mo.uses > 0 && (best < 0 || mo.salience > moments[static_cast<size_t>(best)].salience)) best = k;
            }
            if (best >= 0) replay(moments[static_cast<size_t>(best)], g, cfg);
        }
    }
    fprev = f;
}

void Brain::replay(ReplayMoment& mo, const Genome& g, const Config& cfg) {
    // The value of the remembered state moves toward what followed it.
    const bool use_critic = cfg.nonlinear_critic && critic_ready;
    std::array<float, kCriticUnits> u{};
    const float wlim = cfg.value_w_max;
    const float v = linear_value(mo.feat, g) + (use_critic ? critic(mo.feat, g, &u) : 0.0f);
    const float d = std::clamp(mo.target - v, -cfg.value_max, cfg.value_max);
    float norm = 1.0f;
    each_feature(g, [&](int i) { norm += mo.feat[static_cast<size_t>(i)] * mo.feat[static_cast<size_t>(i)]; });
    const float step = cfg.value_rate * cfg.replay_gain * d / norm;
    each_feature(g, [&](int i) {
        float& w = v_w[static_cast<size_t>(i)];
        w = std::clamp(w + step * mo.feat[static_cast<size_t>(i)], -wlim, wlim);
    });
    if (use_critic) {
        const float cs = cfg.critic_rate * cfg.replay_gain * d / norm;
        for (int k = 0; k < kCriticUnits; ++k) {
            const size_t kk = static_cast<size_t>(k);
            const float uk = u[kk], gk = c_v[kk] * (1.0f - uk * uk);
            c_v[kk] = std::clamp(c_v[kk] + cs * uk, -wlim, wlim);
            c_b[kk] = std::clamp(c_b[kk] + cs * gk, -wlim, wlim);
            float* w = c_w.data() + kk * kFeatures;
            each_feature(g, [&](int i) { w[i] = std::clamp(w[i] + cs * gk * mo.feat[static_cast<size_t>(i)], -wlim, wlim); });
        }
    }
    // The actions that led to it are pushed again, by a share of the lesson.
    const float eta = cfg.learn_rate * g.plasticity / cfg.ticks_per_second * cfg.replay_gain * mo.m;
    const float lim = cfg.normalized_td ? cfg.td_norm_learn_max : cfg.learn_max;
    for (int q = 0; q < mo.n; ++q) {
        const int k = mo.idx[static_cast<size_t>(q)];
        if (k >= g.n_links) continue;
        float& w = dw[static_cast<size_t>(k)];
        w = std::clamp(w + eta * mo.e[static_cast<size_t>(q)], -lim, lim);
    }
    for (int o = 0; o < kOutputs; ++o) {
        float& w = dw_b[static_cast<size_t>(o)];
        w = std::clamp(w + eta * mo.e_b[static_cast<size_t>(o)], -lim, lim);
    }
    if (--mo.uses <= 0) mo = ReplayMoment{};
    else mo.salience *= 0.5f;
    ++replays;
}

void Brain::intend(const Genome& g, const std::array<float, kIntents>& tries, bool learn, const Config& cfg) {
    if (!cfg.slow_intent) {
        z.fill(0.0f);
        return;
    }
    if (--intent_clock > 0) return;
    const int period = std::max(1, static_cast<int>(std::lround(cfg.ticks_per_second / std::max(0.01f, cfg.intent_hz))));
    intent_clock = period;
    const float period_s = static_cast<float>(period) / cfg.ticks_per_second;
    constexpr int n_ctx = kUsedInputs - kIntents;  // the drive reads the senses, not the intents
    // Credit the try just held by the surprise that followed it (REINFORCE
    // on the slow exploration).
    if (learn) {
        const float mbar = intent_m / static_cast<float>(period);
        const float eta = cfg.intent_rate * g.plasticity * period_s;
        const float fk = 1.0f - cfg.intent_forget;
        for (int k = 0; k < kIntents; ++k) {
            const size_t kk = static_cast<size_t>(k);
            ib[kk] = std::clamp((ib[kk] + eta * mbar * ibe[kk]) * fk, -2.0f, 2.0f);
            float* w = iw.data() + kk * kInputs;
            const float* t = ie.data() + kk * kInputs;
            for (int i = 0; i < n_ctx; ++i) w[i] = std::clamp((w[i] + eta * mbar * t[i]) * fk, -2.0f, 2.0f);
        }
    }
    intent_m = 0.0f;
    float norm = 1.0f;
    for (int i = 0; i < n_ctx; ++i)
        if (value_feature(i)) norm += x[static_cast<size_t>(i)] * x[static_cast<size_t>(i)];
    const float lo = std::max(0.01f, cfg.intent_tau_min), hi = std::max(lo, cfg.intent_tau_max);
    const float amp = cfg.intent_explore * std::min(1.0f, g.plasticity);
    for (int k = 0; k < kIntents; ++k) {
        const size_t kk = static_cast<size_t>(k);
        const float tau = lo * std::pow(hi / lo, static_cast<float>(k) / static_cast<float>(kIntents - 1));
        // The try drifts on the unit's own timescale (an Ornstein-Uhlenbeck
        // walk), so a slow unit holds one try for about tau seconds instead
        // of averaging fresh noise away.
        const float a_try = std::exp(-period_s / tau);
        const float b_try = std::sqrt(std::max(0.0f, 1.0f - a_try * a_try));
        z_try[kk] = learn ? a_try * z_try[kk] + b_try * amp * tries[kk] : 0.0f;
        float drive = ib[kk];
        const float* w = iw.data() + kk * kInputs;
        for (int i = 0; i < n_ctx; ++i)
            if (value_feature(i)) drive += w[i] * x[static_cast<size_t>(i)];
        const float target = std::tanh(drive + z_try[kk]);
        const float keep = std::exp(-period_s / tau);
        z[kk] = keep * z[kk] + (1.0f - keep) * target;
        if (learn) {
            // Credit lasts as long as the unit's own memory (at least
            // intent_trace_s), as a running average so slow and fast units'
            // traces have the same size.
            const float tdecay = std::exp(-period_s / std::max(cfg.intent_trace_s, tau)), nt = 1.0f - tdecay;
            ibe[kk] = tdecay * ibe[kk] + nt * z_try[kk];
            float* t = ie.data() + kk * kInputs;
            for (int i = 0; i < n_ctx; ++i)
                t[i] = tdecay * t[i] + (value_feature(i) ? nt * z_try[kk] * x[static_cast<size_t>(i)] / norm : 0.0f);
        }
    }
}

float Brain::wonder(const Config& cfg) {
    if (!cfg.curiosity) return 0.0f;
    if (--cur_clock > 0) return 0.0f;
    const int period = std::max(1, static_cast<int>(std::lround(cfg.curiosity_period_s * cfg.ticks_per_second)));
    cur_clock = period;
    curious = 0.0f;
    if (!p_ready) return 0.0f;
    // Fast and slow running errors; progress is the slow one above the fast
    // one by more than chance (two of its standard errors), so a channel
    // that only flickers gives none.
    const float af = std::min(1.0f, cfg.curiosity_period_s / 15.0f), as = std::min(1.0f, cfg.curiosity_period_s / 60.0f);
    float norm = 1.0f;
    for (float v : p_in) norm += v * v;
    float progress = 0.0f;
    for (int t = 0; t < kCurTargets; ++t) {
        const size_t tt = static_cast<size_t>(t);
        const float change = x[static_cast<size_t>(kCurTarget[tt])] - p_from[tt];
        if (p_ready == 1) cur_var[tt] = change * change;  // first look: scale by the change itself
        cur_var[tt] += as * (change * change - cur_var[tt]);
        // The guess is made in units of the channel's own typical change,
        // so slow and fast channels learn alike.
        const float y = change / std::sqrt(cur_var[tt] + 1e-8f);
        float* w = p_w.data() + tt * kCurIn;
        float pred = 0.0f;
        for (int j = 0; j < kCurIn; ++j) pred += w[j] * p_in[static_cast<size_t>(j)];
        const float err = y - pred;
        const float e2 = std::min(10.0f, err * err);
        if (p_ready == 1) {
            // An untrained guess starts its running errors where it is now,
            // so a channel that never changes never looks like progress.
            err_fast[tt] = err_slow[tt] = e2;
            err_var[tt] = e2 * e2;
        }
        err_fast[tt] += af * (e2 - err_fast[tt]);
        err_slow[tt] += as * (e2 - err_slow[tt]);
        err_var[tt] += as * ((e2 - err_slow[tt]) * (e2 - err_slow[tt]) - err_var[tt]);
        const float chance = 2.0f * std::sqrt(std::max(0.0f, err_var[tt]) * af * 0.5f);
        progress += std::max(0.0f, err_slow[tt] - err_fast[tt] - chance) / std::sqrt(1.0f + cur_n[tt]);
        cur_n[tt] += std::min(1.0f, e2);
        const float step = cfg.curiosity_rate * err / norm;
        for (int j = 0; j < kCurIn; ++j) w[j] = std::clamp(w[j] + step * p_in[static_cast<size_t>(j)], -4.0f, 4.0f);
    }
    p_ready = 2;
    curious = std::min(cfg.curiosity_max, cfg.curiosity_gain * progress);
    if (!std::isfinite(curious)) curious = 0.0f;
    return curious;  // felt through learn(), kept apart from real rewards
}

void Brain::predict(const std::array<float, kOutputs>& act, const Config& cfg) {
    if (!cfg.curiosity) return;
    const int period = std::max(1, static_cast<int>(std::lround(cfg.curiosity_period_s * cfg.ticks_per_second)));
    if (p_ready && cur_clock != period) return;  // only on the tick wonder() ran
    size_t j = 0;
    for (int t = 0; t < kCurTargets; ++t) {
        const float v = x[static_cast<size_t>(kCurTarget[static_cast<size_t>(t)])];
        p_from[static_cast<size_t>(t)] = v;
        p_in[j++] = v;
    }
    for (int s : kCurContext) p_in[j++] = x[static_cast<size_t>(s)];
    for (int o = 0; o < kOutputs; ++o) p_in[j++] = act[static_cast<size_t>(o)];
    p_in[j++] = 1.0f;
    if (!p_ready) p_ready = 1;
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
    const float step = amount * g.plasticity / norm, lim = cfg.normalized_td ? cfg.td_norm_learn_max : cfg.learn_max;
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
