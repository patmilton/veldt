#pragma once
// Uniform-grid spatial hash over a square world [0, size) x [0, size).
// Rebuilt from scratch each tick with a counting sort: O(N), no allocations
// after warm-up, and a stable item order (so iteration is deterministic).

#include <algorithm>
#include <cstdint>
#include <vector>

#include "veldt/vec2.hpp"

namespace veldt {

class SpatialHash {
public:
    SpatialHash(float world_size, float cell_size)
        : cell_(cell_size),
          inv_cell_(1.0f / cell_size),
          dim_(std::max(1, static_cast<int>(std::ceil(world_size / cell_size)))) {
        cell_start_.assign(static_cast<size_t>(dim_ * dim_ + 1), 0);
    }

    // pos_of(i) -> Vec2 for i in [0, n).
    template <class PosFn>
    void build(size_t n, PosFn&& pos_of) {
        std::fill(cell_start_.begin(), cell_start_.end(), 0u);
        item_cell_.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const int c = cell_index(pos_of(i));
            item_cell_[i] = static_cast<uint32_t>(c);
            ++cell_start_[static_cast<size_t>(c) + 1];
        }
        for (size_t c = 1; c < cell_start_.size(); ++c) cell_start_[c] += cell_start_[c - 1];
        items_.resize(n);
        cursor_.assign(cell_start_.begin(), cell_start_.end() - 1);
        for (size_t i = 0; i < n; ++i) items_[cursor_[item_cell_[i]]++] = static_cast<uint32_t>(i);
    }

    // Calls fn(index) for every item in a cell overlapping the square around p
    // with half-width r. Callers must still check the exact distance.
    template <class Fn>
    void query(Vec2 p, float r, Fn&& fn) const {
        const int x0 = clamp_cell(p.x - r), x1 = clamp_cell(p.x + r);
        const int y0 = clamp_cell(p.y - r), y1 = clamp_cell(p.y + r);
        for (int cy = y0; cy <= y1; ++cy) {
            for (int cx = x0; cx <= x1; ++cx) {
                const size_t c = static_cast<size_t>(cy * dim_ + cx);
                for (uint32_t k = cell_start_[c]; k < cell_start_[c + 1]; ++k) fn(items_[k]);
            }
        }
    }

    float cell_size() const { return cell_; }
    int dim() const { return dim_; }

private:
    int clamp_cell(float v) const {
        const int c = static_cast<int>(std::floor(v * inv_cell_));
        return std::clamp(c, 0, dim_ - 1);
    }
    int cell_index(Vec2 p) const { return clamp_cell(p.y) * dim_ + clamp_cell(p.x); }

    float cell_;
    float inv_cell_;
    int dim_;
    std::vector<uint32_t> cell_start_;
    std::vector<uint32_t> cursor_;
    std::vector<uint32_t> item_cell_;
    std::vector<uint32_t> items_;
};

}  // namespace veldt
