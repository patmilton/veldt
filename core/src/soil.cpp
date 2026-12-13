// Soil moisture and fertility, wind, and nuts sprouting into trees.

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {
constexpr float kPi = 3.14159265358979f;
}  // namespace

void World::init_soil() {
    moisture_.clear();
    fertility_.clear();
    soil_n_ = 0;
    if (!cfg_.soil) return;
    soil_n_ = std::max(4, cfg_.soil_cells);
    const size_t n = static_cast<size_t>(soil_n_ * soil_n_);
    moisture_.assign(n, 0.5f);
    fertility_.assign(n, cfg_.fertility_base);
    // Start the moisture at its weather target.
    const float keep = cfg_.moisture_rate;
    cfg_.moisture_rate = 1e6f;
    update_soil(1.0f);
    cfg_.moisture_rate = keep;
    soil_timer_ = 0.0f;
}

namespace {
// Bilinear lookup on an n x n grid of cell centres covering the world.
float sample(const std::vector<float>& g, int n, float world, Vec2 p) {
    const float cell = world / static_cast<float>(n);
    const float gx = std::clamp(p.x / cell - 0.5f, 0.0f, static_cast<float>(n - 1) - 1e-3f);
    const float gy = std::clamp(p.y / cell - 0.5f, 0.0f, static_cast<float>(n - 1) - 1e-3f);
    const int i = static_cast<int>(gx), j = static_cast<int>(gy);
    const float fx = gx - static_cast<float>(i), fy = gy - static_cast<float>(j);
    auto at = [&](int a, int b) { return g[static_cast<size_t>(b * n + a)]; };
    const float top = at(i, j) + (at(i + 1, j) - at(i, j)) * fx;
    const float bot = at(i, j + 1) + (at(i + 1, j + 1) - at(i, j + 1)) * fx;
    return top + (bot - top) * fy;
}
}  // namespace

float World::moisture(Vec2 p) const {
    return soil_n_ ? sample(moisture_, soil_n_, cfg_.world_size, p) : 0.5f;
}
float World::fertility(Vec2 p) const {
    return soil_n_ ? sample(fertility_, soil_n_, cfg_.world_size, p) : 0.5f;
}

float World::lushness(Vec2 p) const {
    if (!soil_n_) return 1.0f;
    // 1 on moist (0.5+), fertile (0.5+) ground; less on dry or worn-out soil.
    return std::clamp(4.0f * std::min(moisture(p), 0.6f) * std::min(fertility(p), 0.6f), 0.05f, 1.0f);
}

void World::enrich(Vec2 p, float amount) {
    if (!soil_n_) return;
    const float cell = cfg_.world_size / static_cast<float>(soil_n_);
    const int i = std::clamp(static_cast<int>(p.x / cell), 0, soil_n_ - 1);
    const int j = std::clamp(static_cast<int>(p.y / cell), 0, soil_n_ - 1);
    float& f = fertility_[static_cast<size_t>(j * soil_n_ + i)];
    f = std::clamp(f + amount, 0.0f, 1.0f);
}

Vec2 World::wind() const {
    if (!cfg_.wind) return {};
    return Vec2::from_angle(wind_angle_) * wind_strength_;
}

float World::exposure(Vec2 p) const { return 0.4f + 0.6f * altitude(p); }

void World::init_trampling() {
    trampling_.clear();
    trail_n_ = 0;
    if (!cfg_.trampling) return;
    trail_n_ = std::max(8, cfg_.fire_cells);
    trampling_.assign(static_cast<size_t>(trail_n_ * trail_n_), 0.0f);
}

float World::trampling_at(Vec2 p) const {
    return trail_n_ ? sample(trampling_, trail_n_, cfg_.world_size, p) : 0.0f;
}

void World::trample(Vec2 p, float dist) {
    if (!trail_n_ || dist <= 0.0f || in_water(p)) return;
    const float cell = cfg_.world_size / static_cast<float>(trail_n_);
    const int i = std::clamp(static_cast<int>(p.x / cell), 0, trail_n_ - 1);
    const int j = std::clamp(static_cast<int>(p.y / cell), 0, trail_n_ - 1);
    float& t = trampling_[static_cast<size_t>(j * trail_n_ + i)];
    t = std::min(1.0f, t + cfg_.trample_rate * dist);
}

void World::update_weather(float dt) {
    if (cfg_.rain) {
        if (rain_timer_ > 0.0f) {
            rain_timer_ = std::max(0.0f, rain_timer_ - dt);
            rain_ = std::min(1.0f, rain_ + 0.25f * dt);
        } else {
            rain_ = std::max(0.0f, rain_ - 0.18f * dt);
            const float season_wet = year_event_ == 1 ? 0.2f : (1.1f - 0.3f * std::fabs(warmth()));
            const float rate = cfg_.rain_rate * season_wet * curriculum() / std::max(1.0f, cfg_.seconds_per_day);
            if (rate > 0.0f && rng_.chance(std::min(1.0f, rate * dt))) {
                rain_timer_ = cfg_.rain_duration_s * rng_.range(0.5f, 1.5f);
            }
        }
    } else {
        rain_ = 0.0f;
        rain_timer_ = 0.0f;
    }
    // Dynamic ponds: shrink in droughts, recover in rain/normal seasons.
    if (cfg_.water && cfg_.seasons && !ponds_.empty()) {
        const float mult = year_event_ == 1 ? (1.0f - cfg_.drought_pond_shrink) : (1.0f + 0.05f * rain_);
        const float rate = std::min(1.0f, 0.015f * dt);
        for (auto& pd : ponds_) {
            const float base = pd.base_radius > 0.0f ? pd.base_radius : pd.radius;
            pd.base_radius = base;
            const float target = std::max(1.5f, base * mult);
            pd.radius += (target - pd.radius) * rate;
        }
    }
    // Trampled desire paths slowly grow back with lush grass.
    if (trail_n_ && !trampling_.empty()) {
        const float cell = cfg_.world_size / static_cast<float>(trail_n_);
        for (int j = 0; j < trail_n_; ++j)
            for (int i = 0; i < trail_n_; ++i) {
                float& t = trampling_[static_cast<size_t>(j * trail_n_ + i)];
                if (t <= 0.0f) continue;
                const Vec2 c{(static_cast<float>(i) + 0.5f) * cell, (static_cast<float>(j) + 0.5f) * cell};
                t = std::max(0.0f, t - cfg_.trample_regrow * lushness(c) * dt);
            }
    }
}

void World::update_soil(float dt) {
    // Wind wanders.
    if (cfg_.wind) {
        wind_angle_ += rng_.normal() * 0.05f * std::sqrt(dt);
        if (wind_angle_ > kPi) wind_angle_ -= 2.0f * kPi;
        if (wind_angle_ < -kPi) wind_angle_ += 2.0f * kPi;
        const float target = 0.3f + 0.25f * std::max(0.0f, -warmth()) + 0.25f * rain_;  // windier in winter and storms
        wind_strength_ = std::clamp(wind_strength_ + (target - wind_strength_) * 0.01f * dt + rng_.normal() * 0.03f * std::sqrt(dt), 0.0f, 1.0f);
    }
    update_weather(dt);
    if (!soil_n_) return;
    const float cell = cfg_.world_size / static_cast<float>(soil_n_);
    const float dry_season = 0.1f * std::max(0.0f, warmth()) + (year_event_ == 1 ? 0.2f : 0.0f);
    const float k = std::min(1.0f, cfg_.moisture_rate * dt);
    const float back = std::min(1.0f, cfg_.fertility_return * dt);
    for (int j = 0; j < soil_n_; ++j)
        for (int i = 0; i < soil_n_; ++i) {
            const Vec2 c{(static_cast<float>(i) + 0.5f) * cell, (static_cast<float>(j) + 0.5f) * cell};
            float wet = 0.0f;
            for (const auto& p : ponds_) {
                const float d = std::max(0.0f, (p.center - c).len() - p.radius);
                wet = std::max(wet, std::exp(-d / cfg_.pond_wetting));
            }
            const float target = std::clamp(0.4f + 0.5f * wet + 0.45f * rain_ - 0.3f * altitude(c) - dry_season, 0.0f, 1.0f);
            const size_t idx = static_cast<size_t>(j * soil_n_ + i);
            moisture_[idx] += (target - moisture_[idx]) * k;
            fertility_[idx] += (cfg_.fertility_base - fertility_[idx]) * back;
        }
}

}  // namespace veldt
