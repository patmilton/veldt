// Object spatial index: a uniform grid of object indices, kept exact while
// objects move (see World::objects_near in world.hpp).
#include "object_index.hpp"

namespace veldt {

namespace {
constexpr float kObjCell = 4.0f;  // grid cell size in world units
}

int World::objg_cell(Vec2 p) const {
    const int cx = std::clamp(static_cast<int>(std::floor(p.x * objg_inv_cell_)), 0, objg_dim_ - 1);
    const int cy = std::clamp(static_cast<int>(std::floor(p.y * objg_inv_cell_)), 0, objg_dim_ - 1);
    return cy * objg_dim_ + cx;
}

void World::objg_ensure() const {
    if (objg_ok_ && objg_cell_of_.size() == objects_.size()) return;
    objg_inv_cell_ = 1.0f / kObjCell;
    objg_dim_ = std::max(1, static_cast<int>(std::ceil(cfg_.world_size / kObjCell)));
    objg_cells_.resize(static_cast<size_t>(objg_dim_ * objg_dim_));
    for (auto& b : objg_cells_) b.clear();
    objg_cell_of_.resize(objects_.size());
    for (size_t i = 0; i < objects_.size(); ++i) {
        const int c = objg_cell(objects_[i].pos);
        objg_cell_of_[i] = static_cast<uint32_t>(c);
        objg_cells_[static_cast<size_t>(c)].push_back(static_cast<uint32_t>(i));
    }
    objg_ok_ = true;
}

void World::objg_moved(size_t i) const {
    if (!objg_ok_ || i >= objg_cell_of_.size()) return;
    const uint32_t c = static_cast<uint32_t>(objg_cell(objects_[i].pos));
    const uint32_t old = objg_cell_of_[i];
    if (c == old) return;
    auto& from = objg_cells_[old];
    const auto it = std::find(from.begin(), from.end(), static_cast<uint32_t>(i));
    if (it != from.end()) { *it = from.back(); from.pop_back(); }
    objg_cells_[c].push_back(static_cast<uint32_t>(i));
    objg_cell_of_[i] = c;
}

void World::objg_added() const {
    if (!objg_ok_) return;
    if (objg_cell_of_.size() + 1 != objects_.size()) { objg_ok_ = false; return; }
    const size_t i = objects_.size() - 1;
    const uint32_t c = static_cast<uint32_t>(objg_cell(objects_[i].pos));
    objg_cell_of_.push_back(c);
    objg_cells_[c].push_back(static_cast<uint32_t>(i));
}

}  // namespace veldt
