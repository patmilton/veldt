// Shelter: wind blocked by things upwind, and heat held in by things close
// around a body. No rule builds a shelter; these are just consequences of
// where stones, branches, trees and hills lie.

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr int kEnclosureSides = 8;

// How much an object of these properties blocks wind and closes a side:
// heavy and long things block, small soft ones barely.
float blocking(const PhysicalProps& p) { return 0.25f * p.mass + 0.2f * p.length; }

int side_of(Vec2 d) {
    float a = std::atan2(d.y, d.x);
    if (a < 0.0f) a += 2.0f * kPi;
    return std::min(kEnclosureSides - 1, static_cast<int>(a / (2.0f * kPi) * kEnclosureSides));
}
}  // namespace

World::ShelterHere World::shelter_at(Vec2 p) const {
    ShelterHere out;
    if (!cfg_.shelter) return out;
    const Vec2 up = Vec2::from_angle(wind_angle_) * -1.0f;  // toward where the wind comes from
    const float R = cfg_.windbreak_range, E = cfg_.enclosure_range;
    float block = 0.0f;
    unsigned sides = 0;
    for (const auto& o : objects_) {
        if (o.held_by != 0) continue;
        const Vec2 d = o.pos - p;
        const float d2 = d.len2();
        if (d2 >= R * R || d2 < 1e-8f) continue;
        const float dist = std::sqrt(d2);
        const float b = blocking(object_props(o));
        if (d.dot(up) > 0.7f * dist) block += b * (1.0f - dist / R);
        if (dist < E && b >= 0.2f) sides |= 1u << side_of(d);
    }
    for (const auto& t : trees_) {
        const Vec2 d = t.pos - p;
        const float dist = std::max(1e-3f, d.len());
        const float edge = std::max(0.0f, dist - t.radius);
        if (edge >= R) continue;
        if (d.dot(up) > 0.5f * dist || dist < t.radius) block += 0.7f * (1.0f - edge / R);
        if (edge < E) {
            // A canopy closes every side it spans.
            const float half = dist <= t.radius ? kPi : std::asin(std::min(1.0f, t.radius / dist));
            const float a0 = std::atan2(d.y, d.x);
            for (int k = 0; k < kEnclosureSides; ++k) {
                const float centre = (static_cast<float>(k) + 0.5f) * 2.0f * kPi / kEnclosureSides;
                float diff = std::fabs(std::remainder(centre - a0, 2.0f * kPi));
                if (diff <= half + kPi / kEnclosureSides) sides |= 1u << k;
            }
        }
    }
    // Higher ground upwind is a windbreak too.
    if (cfg_.terrain) block += std::clamp((altitude(p + up * 6.0f) - altitude(p)) * 4.0f, 0.0f, 0.6f);
    out.windbreak = std::min(1.0f, block);
    int n = 0;
    for (int k = 0; k < kEnclosureSides; ++k) n += (sides >> k) & 1u;
    out.enclosure = std::clamp(static_cast<float>(n - 2) / 5.0f, 0.0f, 1.0f);
    return out;
}

float World::felt_temp(Vec2 p, const ShelterHere& s) const {
    float t = ambient_temp(p);
    if (cfg_.wind) {
        const float chill = (cfg_.wind_chill + (cfg_.shelter ? cfg_.winter_wind_chill * std::max(0.0f, -warmth()) : 0.0f)) *
                            wind_strength_ * exposure(p);
        t += chill * s.windbreak;
    }
    return t + cfg_.enclosure_warmth * s.enclosure;
}

}  // namespace veldt
