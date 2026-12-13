// Shelter: wind blocked by things upwind, and heat held in by things close
// around a body. No rule builds a shelter; these are just consequences of
// where stones, branches, trees and hills lie.

#include <algorithm>
#include <cmath>

#include "object_index.hpp"
#include "veldt/world.hpp"

namespace veldt {

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr int kEnclosureSides = 8;
constexpr float kCanopyBreak = 0.4f;  // wind a canopy takes out
// Shade (v19). The sun is high, so a crown shades the ground under it and a
// little past its edge; a trunk or stones close by shade a body a little; a
// closer surround shades it more.
constexpr float kCanopyShade = 0.65f;   // under a crown
constexpr float kCanopyFringe = 1.5f;   // units past the crown's edge the shade fades over
constexpr float kTrunkShade = 0.15f;    // a trunk within enclosure range
constexpr float kEnclosureShade = 0.6f; // a full enclosure
// Enclosure (v19): each of the 8 sides is closed by what fills it, up to 1.
// A loose stone or branch closes 0.85 of each side its body reaches into,
// one wedged into a pile (or against a trunk) all of it; a trunk closes its
// sides fully. The closed
// sides n (0..8) give enclosure = min(1, (n / 7)^kEnclosureCurve): one side
// already counts a little, seven make a full enclosure. (Before v19 it was
// (n - 2) / 5 over whole sides, nothing at all for one or two.)
constexpr float kLooseClose = 0.85f;
constexpr float kFullSides = 7.0f;
constexpr float kEnclosureCurve = 1.3f;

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
    float side[kEnclosureSides] = {};
    float open_sky = 1.0f;  // share of the sun getting through
    float open_rain = 1.0f; // share of rain getting through (v22)
    objects_near(p, R, true, [&](size_t i) {
        const Object& o = objects_[i];
        if (o.held_by != 0) return;
        const Vec2 d = o.pos - p;
        const float d2 = d.len2();
        if (d2 >= R * R || d2 < 1e-8f) return;
        const float dist = std::sqrt(d2);
        const float b = blocking(object_props(o));
        if (d.dot(up) > 0.7f * dist) block += b * (1.0f - dist / R);
        if (dist < E && b >= 0.2f) {
            // Like a trunk, an object closes each side its body reaches into
            // (one, or two when it straddles a boundary).
            const float close = wedged_at(i) ? 1.0f : kLooseClose;
            const float a = std::atan2(d.y, d.x);
            const float half = std::min(kPi / kEnclosureSides, std::asin(std::min(1.0f, kObjectRadius[o.kind] / dist)));
            const int s0 = side_of(Vec2::from_angle(a - half)), s1 = side_of(Vec2::from_angle(a + half));
            side[s0] = std::min(1.0f, side[s0] + close);
            if (s1 != s0) side[s1] = std::min(1.0f, side[s1] + close);
        }
    });
    for (const auto& t : trees_) {
        const Vec2 d = t.pos - p;
        const float dist = std::max(1e-3f, d.len());
        // Leaves slow the wind under and just downwind of a canopy, but let
        // much of it through: a tree is a moderate windbreak, not a wall.
        const float edge = std::max(0.0f, dist - t.radius);
        if (edge >= R) continue;
        if (dist < t.radius) block += kCanopyBreak;
        else if (d.dot(up) > 0.5f * dist) block += kCanopyBreak * (1.0f - edge / R);
        if (edge < kCanopyFringe) {
            const float f = 1.0f - edge / kCanopyFringe;
            open_sky *= 1.0f - kCanopyShade * f;
            open_rain *= 1.0f - 0.55f * f;
        }
        // Only the trunk is solid: it closes the one or two sides it fills,
        // like a big stone would. The rest of an enclosure has to come
        // from other things lying close around.
        if (dist - kTrunkRadius < E) {
            const float half = std::min(kPi / kEnclosureSides, std::asin(std::min(1.0f, kTrunkRadius / dist)));
            side[side_of(Vec2::from_angle(std::atan2(d.y, d.x) - half))] = 1.0f;
            side[side_of(Vec2::from_angle(std::atan2(d.y, d.x) + half))] = 1.0f;
            open_sky *= 1.0f - kTrunkShade;
        }
    }
    // Rocky alcove boulders (v22): solid rock walls with overhead cover.
    for (const auto& b : boulders_) {
        const Vec2 d = b.pos - p;
        const float dist = std::max(1e-3f, d.len());
        const float edge = std::max(0.0f, dist - b.radius);
        if (edge < R && d.dot(up) > 0.5f * dist) block += 0.9f * (1.0f - edge / R);
        if (edge < E) {
            const float a = std::atan2(d.y, d.x);
            const float half = std::min(2.0f * kPi / kEnclosureSides, std::asin(std::min(1.0f, b.radius / dist)));
            const int s0 = side_of(Vec2::from_angle(a - half)), s1 = side_of(Vec2::from_angle(a + half));
            side[s0] = 1.0f;
            side[s1] = 1.0f;
            side[side_of(Vec2::from_angle(a))] = 1.0f;
            open_sky *= 0.8f;
        }
        if (b.overhang && edge < 2.8f) {
            const float f = 1.0f - edge / 2.8f;
            open_sky *= 1.0f - 0.75f * f;
            open_rain *= 1.0f - 0.9f * f;
        }
    }
    // Higher ground upwind is a windbreak too.
    if (cfg_.terrain) block += std::clamp((altitude(p + up * 6.0f) - altitude(p)) * 4.0f, 0.0f, 0.6f);
    out.windbreak = std::min(1.0f, block);
    float n = 0.0f;
    for (int k = 0; k < kEnclosureSides; ++k) n += side[k];
    out.enclosure = std::min(1.0f, std::pow(n / kFullSides, kEnclosureCurve));
    open_sky *= 1.0f - kEnclosureShade * out.enclosure;
    open_rain *= 1.0f - 0.45f * out.enclosure;
    out.shade = std::clamp(1.0f - open_sky, 0.0f, 1.0f);
    out.rain_cover = std::clamp(1.0f - open_rain, 0.0f, 1.0f);
    return out;
}

float World::felt_temp(Vec2 p, const ShelterHere& s) const {
    const float air = ambient_temp(p);
    float t = air;
    if (cfg_.wind) {
        const float chill = (cfg_.wind_chill + (cfg_.shelter ? cfg_.winter_wind_chill * World::chill() : 0.0f)) *
                            wind_strength_ * exposure(p);
        t += chill * s.windbreak;
    }
    // Shade cools only in warm daylight (v19): no sun, or cold air, and it
    // changes nothing, so it never makes a cold night colder.
    const float sun = light() * std::max(0.0f, air);
    t -= cfg_.shade_cooling * s.shade * sun;
    // Trapped warmth matters in the cold and fades out as the air warms
    // (v19), so a nook does not bake its occupant in midsummer.
    const float trapped = 1.0f - std::clamp(air / 0.5f, 0.0f, 1.0f);
    return t + cfg_.enclosure_warmth * s.enclosure * trapped;
}

}  // namespace veldt
