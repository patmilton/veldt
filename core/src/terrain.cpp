// Terrain: smooth hills made from the world seed. See Config "Terrain".

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {

// A repeatable random value in [0,1) for a lattice point.
float lattice(uint64_t seed, int x, int y, int octave) {
    uint64_t h = seed * 0x9E3779B97F4A7C15ULL;
    h ^= static_cast<uint64_t>(static_cast<uint32_t>(x)) * 0xBF58476D1CE4E5B9ULL;
    h ^= static_cast<uint64_t>(static_cast<uint32_t>(y)) * 0x94D049BB133111EBULL;
    h ^= static_cast<uint64_t>(octave) * 0xD6E8FEB86659FD93ULL;
    h ^= h >> 31;
    h *= 0x7FB5D329728EA185ULL;
    h ^= h >> 27;
    return static_cast<float>(h >> 40) / static_cast<float>(1ULL << 24);
}

float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

float value_noise(uint64_t seed, float x, float y, int octave) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const float fx = smooth(x - static_cast<float>(ix)), fy = smooth(y - static_cast<float>(iy));
    const float a = lattice(seed, ix, iy, octave), b = lattice(seed, ix + 1, iy, octave);
    const float c = lattice(seed, ix, iy + 1, octave), d = lattice(seed, ix + 1, iy + 1, octave);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

}  // namespace

void World::build_terrain() {
    height_.clear();
    height_n_ = 0;
    if (!cfg_.terrain) return;
    const float s = cfg_.world_size;
    height_n_ = static_cast<int>(s / 2.0f) + 1;  // a sample every 2 units
    height_.resize(static_cast<size_t>(height_n_ * height_n_));
    const float step = s / static_cast<float>(height_n_ - 1);
    float lo = 1e9f, hi = -1e9f;
    for (int j = 0; j < height_n_; ++j)
        for (int i = 0; i < height_n_; ++i) {
            const float x = static_cast<float>(i) * step, y = static_cast<float>(j) * step;
            float h = 0.0f, amp = 1.0f, cell = cfg_.terrain_cell;
            for (int o = 0; o < 3; ++o) {
                h += amp * value_noise(cfg_.seed + 7777, x / cell, y / cell, o);
                amp *= 0.45f;
                cell *= 0.5f;
            }
            height_[static_cast<size_t>(j * height_n_ + i)] = h;
            lo = std::min(lo, h);
            hi = std::max(hi, h);
        }
    for (auto& h : height_) h = (h - lo) / std::max(1e-6f, hi - lo);
}

float World::altitude(Vec2 p) const {
    if (height_n_ < 2) return 0.0f;
    const float step = cfg_.world_size / static_cast<float>(height_n_ - 1);
    const float gx = std::clamp(p.x / step, 0.0f, static_cast<float>(height_n_ - 1) - 1e-3f);
    const float gy = std::clamp(p.y / step, 0.0f, static_cast<float>(height_n_ - 1) - 1e-3f);
    const int i = static_cast<int>(gx), j = static_cast<int>(gy);
    const float fx = gx - static_cast<float>(i), fy = gy - static_cast<float>(j);
    auto at = [&](int a, int b) { return height_[static_cast<size_t>(b * height_n_ + a)]; };
    const float top = at(i, j) + (at(i + 1, j) - at(i, j)) * fx;
    const float bot = at(i, j + 1) + (at(i + 1, j + 1) - at(i, j + 1)) * fx;
    return top + (bot - top) * fy;
}

Vec2 World::altitude_gradient(Vec2 p) const {
    if (height_n_ < 2) return {};
    const float e = 1.0f;
    return {(altitude({p.x + e, p.y}) - altitude({p.x - e, p.y})) / (2.0f * e),
            (altitude({p.x, p.y + e}) - altitude({p.x, p.y - e})) / (2.0f * e)};
}

float World::slope_factor(Vec2 p, Vec2 dir) const {
    if (height_n_ < 2) return 1.0f;
    const float slope = altitude_gradient(p).dot(dir) * cfg_.hill_height;  // rise per unit moved
    return std::clamp(1.0f - cfg_.climb_factor * slope, 0.5f, 1.3f);
}

std::vector<float> World::altitude_grid(int n) const {
    std::vector<float> g(static_cast<size_t>(n * n), 0.0f);
    if (n < 2) return g;
    const float step = cfg_.world_size / static_cast<float>(n - 1);
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) g[static_cast<size_t>(j * n + i)] = altitude({static_cast<float>(i) * step, static_cast<float>(j) * step});
    return g;
}

}  // namespace veldt
