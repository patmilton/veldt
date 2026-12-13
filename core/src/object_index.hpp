#pragma once
// Object spatial index: the template half (see World::objects_near in
// world.hpp). Included by the .cpp files that query loose objects.

#include <algorithm>
#include <deque>
#include <vector>

#include "veldt/world.hpp"

namespace veldt {

// Scratch lists for objects_near, one per nesting depth and thread (a query
// may run inside another's callback, e.g. wedged() inside the shove loop).
struct ObjNearScratch {
    std::deque<std::vector<uint32_t>> lists;  // a deque: growing it keeps outer lists in place
    int depth = 0;
};
inline thread_local ObjNearScratch t_obj_near;

template <class Fn>
void World::objects_near(Vec2 p, float r, bool sorted, Fn&& fn) const {
    if (!objg_use_) {  // the plain scan: every object, in order
        for (size_t i = 0; i < objects_.size(); ++i) fn(i);
        return;
    }
    objg_ensure();
    const auto cell = [&](float v) { return std::clamp(static_cast<int>(std::floor(v * objg_inv_cell_)), 0, objg_dim_ - 1); };
    const int x0 = cell(p.x - r), x1 = cell(p.x + r), y0 = cell(p.y - r), y1 = cell(p.y + r);
    ObjNearScratch& sc = t_obj_near;
    if (static_cast<int>(sc.lists.size()) <= sc.depth) sc.lists.resize(static_cast<size_t>(sc.depth) + 1);
    std::vector<uint32_t>& list = sc.lists[static_cast<size_t>(sc.depth)];
    list.clear();
    for (int cy = y0; cy <= y1; ++cy)
        for (int cx = x0; cx <= x1; ++cx) {
            const auto& bucket = objg_cells_[static_cast<size_t>(cy * objg_dim_ + cx)];
            list.insert(list.end(), bucket.begin(), bucket.end());
        }
    if (sorted) std::sort(list.begin(), list.end());
    ++sc.depth;
    // Index by position: the callback may start a nested query, which uses
    // the next list, but must not add objects (that would only append).
    for (size_t k = 0; k < list.size(); ++k) fn(static_cast<size_t>(list[k]));
    --sc.depth;
}

}  // namespace veldt
