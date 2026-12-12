#pragma once
// Genome conversion shared by world snapshots and saved families.
//
// Save format v12 widened the senses from 64 to 80 and replaced two kinds of
// sense: slot 54 (what kind of object is held) and 57..62 (each kind of
// object in sight) became property senses (hardness, length, edibility, by
// side). Weights on the senses that kept their meaning (0..53, 55, 56) carry
// over; weights on the replaced and new senses start at zero, so a loaded
// creature behaves as before and evolution starts fresh on the new senses.

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "snapshot_v8.hpp"
#include "snapshot_v11.hpp"
#include "veldt/genome.hpp"

namespace veldt {

inline bool v11_sense_kept(int i) { return i <= 53 || i == 55 || i == 56; }

// Copies one [rows][v11::kInputs] block into [rows][kInputs], kept columns only.
template <size_t NOld, size_t NNew>
void copy_kept_columns(std::array<float, NNew>& to, const std::array<float, NOld>& from) {
    constexpr size_t rows = NOld / v11::kInputs;
    static_assert(rows * kInputs == NNew);
    for (size_t r = 0; r < rows; ++r)
        for (int i = 0; i < v11::kInputs; ++i)
            if (v11_sense_kept(i)) to[r * kInputs + static_cast<size_t>(i)] = from[r * v11::kInputs + static_cast<size_t>(i)];
}

inline Genome genome_from_v11(const v11::Genome& o) {
    Genome g;
    copy_kept_columns(g.w_in, o.w_in);
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = o.w_out;
    copy_kept_columns(g.w_direct, o.w_direct);
    g.b_out = o.b_out;
    g.hidden = o.hidden;
    g.size = o.size;
    g.speed = o.speed;
    g.vision = o.vision;
    g.hue = o.hue;
    g.kin_tag = o.kin_tag;
    g.coat = o.coat;
    g.diet = o.diet;
    g.plasticity = o.plasticity;
    return g;
}

// v8 genomes are v9..v11 genomes without the plasticity gene at the end.
inline v11::Genome genome_v11_from_v8(const v8::Genome& o) {
    v11::Genome g;
    std::memcpy(static_cast<void*>(&g), &o, std::min(sizeof(v8::Genome), offsetof(v11::Genome, plasticity)));
    return g;
}

inline Genome genome_from_v8(const v8::Genome& o) { return genome_from_v11(genome_v11_from_v8(o)); }

}  // namespace veldt
