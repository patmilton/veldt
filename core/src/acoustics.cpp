// Sound through obstacles (save format v18). A call loses loudness to what
// lies on the straight line between caller and listener: loose objects by
// their physical properties, tree trunks and crowns, other bodies, and hill
// crests that rise above the line between the two heads. Deep sound bends
// round obstacles and shrill sound does not, so the same wall muffles a
// shrill call far more than a deep one. No rule says "shelter is quiet";
// it follows from where stones, trees and hills lie.
//
// Obstacles are gathered into a small grid once per tick (lazily, derived
// from positions, never saved), and each heard call walks the grid cells
// its line crosses.

#include <algorithm>
#include <atomic>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {
constexpr float kOcclCell = 4.0f;    // grid cell size, world units
constexpr float kMaxDamping = 8.0f;  // past this, nothing gets through (exp(-8) ~ 0.0003)

// How much one loose object muffles a call, before pitch: heavy, hard things
// block; long ones fill more of the line; a fruit barely matters.
float object_damping(const PhysicalProps& p) {
    return p.mass * (0.4f + 0.6f * p.hardness) * (1.0f + 0.5f * p.length);
}

// Does the segment a -> a + d (|d|^2 = dd) pass within r of c?
// Ids for obstacle-grid builds, unique across worlds, so a thread's stamps
// know when the grid they were sized for is gone.
std::atomic<uint64_t> next_occl_gen{0};
struct VisitStamps {
    std::vector<uint32_t> stamp;
    uint32_t now = 0;
    uint64_t gen = ~0ull;
};
thread_local VisitStamps visit_stamps;

bool segment_hits(Vec2 a, Vec2 d, float dd, Vec2 c, float r) {
    const Vec2 ac = c - a;
    const float t = dd > 1e-8f ? std::clamp(ac.dot(d) / dd, 0.0f, 1.0f) : 0.0f;
    const Vec2 q = a + d * t - c;
    return q.len2() < r * r;
}
}  // namespace

void World::build_occluders() const {
    occl_built_for_ = tick_;
    occl_.clear();
    if (!cfg_.occlusion) return;
    // Which stones and branches are wedged (World::wedged, shared with
    // shelter_at through the derived wedged flags).
    refresh_wedged();
    for (size_t i = 0; i < objects_.size(); ++i) {
        const Object& o = objects_[i];
        if (!o.alive || o.held_by != 0 || o.thrown_by != 0) continue;
        float damp = cfg_.occl_object * object_damping(object_props(o));
        if (damp <= 0.0f) continue;
        if (wedged_[i]) damp *= cfg_.occl_wedged;
        occl_.push_back({o.pos, kObjectRadius[o.kind], damp, 0});
    }
    for (const auto& t : trees_) {
        if (!t.alive) continue;
        occl_.push_back({t.pos, kTrunkRadius, cfg_.occl_trunk, 0});
        if (cfg_.occl_canopy > 0.0f) occl_.push_back({t.pos, t.radius, cfg_.occl_canopy, 0});
    }
    for (const auto& b : boulders_) occl_.push_back({b.pos, b.radius, cfg_.occl_trunk * 1.4f, 0});
    if (cfg_.occl_body > 0.0f)
        for (const auto& c : creatures_)
            if (c.alive) occl_.push_back({c.pos, c.radius, cfg_.occl_body, c.id});

    // Counting sort into the cells each obstacle's box covers.
    occl_dim_ = std::max(1, static_cast<int>(std::ceil(cfg_.world_size / kOcclCell)));
    const size_t cells = static_cast<size_t>(occl_dim_ * occl_dim_);
    occl_cell_start_.assign(cells + 1, 0u);
    auto span = [&](float v, float r, int& lo, int& hi) {
        lo = std::clamp(static_cast<int>(std::floor((v - r) / kOcclCell)), 0, occl_dim_ - 1);
        hi = std::clamp(static_cast<int>(std::floor((v + r) / kOcclCell)), 0, occl_dim_ - 1);
    };
    for (const auto& o : occl_) {
        int x0, x1, y0, y1;
        span(o.pos.x, o.r, x0, x1);
        span(o.pos.y, o.r, y0, y1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) ++occl_cell_start_[static_cast<size_t>(y * occl_dim_ + x) + 1];
    }
    for (size_t c = 1; c <= cells; ++c) occl_cell_start_[c] += occl_cell_start_[c - 1];
    occl_items_.resize(occl_cell_start_[cells]);
    std::vector<uint32_t>& cursor = occl_cursor_;
    cursor.assign(occl_cell_start_.begin(), occl_cell_start_.end() - 1);
    for (size_t k = 0; k < occl_.size(); ++k) {
        int x0, x1, y0, y1;
        span(occl_[k].pos.x, occl_[k].r, x0, x1);
        span(occl_[k].pos.y, occl_[k].r, y0, y1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) occl_items_[cursor[static_cast<size_t>(y * occl_dim_ + x)]++] = static_cast<uint32_t>(k);
    }
    occl_gen_ = next_occl_gen.fetch_add(1, std::memory_order_relaxed) + 1;
}

float World::sound_transmission(Vec2 from, Vec2 to, float pitch, uint64_t skip_a, uint64_t skip_b) const {
    if (!cfg_.occlusion) return 1.0f;
    const float scale = cfg_.occl_diffraction(std::clamp(pitch, 0.0f, 1.0f));
    if (scale <= 0.0f) return 1.0f;
    const float limit = kMaxDamping / scale;
    float damp = 0.0f;
    const Vec2 d = to - from;
    const float dd = d.len2();

    // Ground: the highest a crest rises above the line between the heads.
    if (cfg_.terrain && height_n_ >= 2 && cfg_.occl_hill > 0.0f) {
        const float H = cfg_.hill_height, ear = cfg_.occl_ear_height;
        const float ha = altitude(from) * H + ear, hb = altitude(to) * H + ear;
        const int n = std::clamp(static_cast<int>(std::sqrt(dd) / 4.0f), 1, 14);
        float rise = 0.0f;
        for (int k = 1; k <= n; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(n + 1);
            rise = std::max(rise, altitude(from + d * t) * H - (ha + (hb - ha) * t));
        }
        damp += cfg_.occl_hill * rise;
        if (damp >= limit) return 0.0f;
    }

    // Things on the ground: walk the grid cells the line crosses.
    if (occl_built_for_ != tick_) build_occluders();
    if (occl_.empty()) return std::exp(-damp * scale);
    // Visit stamps are per thread, so calls from the think pool never share
    // a write (they only dedupe obstacles spanning several cells).
    VisitStamps& vs = visit_stamps;
    if (vs.gen != occl_gen_ || vs.stamp.size() != occl_.size()) {
        vs.stamp.assign(occl_.size(), 0u);
        vs.now = 0;
        vs.gen = occl_gen_;
    }
    if (++vs.now == 0) {  // wrapped: clear the stamps
        std::fill(vs.stamp.begin(), vs.stamp.end(), 0u);
        vs.now = 1;
    }
    const uint32_t stamp = vs.now;
    uint32_t* const occl_stamp_ = vs.stamp.data();
    auto cell_of = [&](float v) { return std::clamp(static_cast<int>(std::floor(v / kOcclCell)), 0, occl_dim_ - 1); };
    int x = cell_of(from.x), y = cell_of(from.y);
    const int xe = cell_of(to.x), ye = cell_of(to.y);
    const int sx = d.x > 0.0f ? 1 : (d.x < 0.0f ? -1 : 0), sy = d.y > 0.0f ? 1 : (d.y < 0.0f ? -1 : 0);
    constexpr float kInf = 1e30f;
    float tx = sx ? ((static_cast<float>(x + (sx > 0)) * kOcclCell) - from.x) / d.x : kInf;
    float ty = sy ? ((static_cast<float>(y + (sy > 0)) * kOcclCell) - from.y) / d.y : kInf;
    const float dtx = sx ? kOcclCell / std::fabs(d.x) : kInf, dty = sy ? kOcclCell / std::fabs(d.y) : kInf;
    for (int guard = 0; guard < 4 * occl_dim_ + 4; ++guard) {
        const size_t c = static_cast<size_t>(y * occl_dim_ + x);
        for (uint32_t k = occl_cell_start_[c]; k < occl_cell_start_[c + 1]; ++k) {
            const uint32_t i = occl_items_[k];
            if (occl_stamp_[i] == stamp) continue;
            occl_stamp_[i] = stamp;
            const Occluder& o = occl_[i];
            if (o.creature != 0 && (o.creature == skip_a || o.creature == skip_b)) continue;
            if (!segment_hits(from, d, dd, o.pos, o.r)) continue;
            damp += o.damp;
            if (damp >= limit) return 0.0f;
        }
        if (x == xe && y == ye) break;
        if (tx < ty) { x += sx; tx += dtx; } else { y += sy; ty += dty; }
        if (x < 0 || y < 0 || x >= occl_dim_ || y >= occl_dim_) break;
    }
    return std::exp(-damp * scale);
}

float World::heard_loudness_at(float loud, float pitch, Vec2 from, Vec2 to, uint64_t caller_id, uint64_t listener_id,
                               float* dist) const {
    const float l = heard_loudness(loud, pitch, to - from, dist);
    if (l <= 0.0f) return 0.0f;
    return l * sound_transmission(from, to, pitch, caller_id, listener_id);
}

}  // namespace veldt
