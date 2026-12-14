#include "veldt/genome.hpp"

#include <algorithm>
#include <cmath>

namespace veldt {

namespace {

float clamp_w(float w) { return std::clamp(w, -8.0f, 8.0f); }

void mutate_value(float& w, Rng& rng, float prob, float sigma, float reset_prob) {
    if (rng.chance(prob)) w += rng.normal() * sigma;
    if (rng.chance(reset_prob)) w = rng.normal() * 0.5f;
    w = clamp_w(w);
}

float mutate_gene(float v, Rng& rng, float sigma, float lo, float hi) {
    return std::clamp(v * (1.0f + rng.normal() * sigma), lo, hi);
}

// Time constant of a new neuron: mostly instant (like the v17 founders), now
// and then a slow memory, log-spread from 1 s to about 30 s at 30 Hz.
float new_leak(Rng& rng) {
    if (!rng.chance(0.2f)) return 1.0f;
    const float fast = std::log(1.0f / 30.0f), slowest = std::log(1.0f / 900.0f);
    return std::clamp(std::exp(fast + (slowest - fast) * rng.uniform()), 1.0f / 900.0f, 1.0f);
}

// A uniformly random possible link: any sense or hidden neuron to any hidden
// neuron or action. Returns false when it already exists.
bool random_link(const Genome& g, Rng& rng, int n_in, uint32_t& src, uint32_t& dst) {
    const int ns = n_in + g.hidden, nd = g.hidden + kOutputs;
    const int a = rng.below(ns), b = rng.below(nd);
    src = a < n_in ? input_id(a) : g.nodes[static_cast<size_t>(a - n_in)].id;
    dst = b < g.hidden ? g.nodes[static_cast<size_t>(b)].id : output_id(b - g.hidden);
    return g.find_link(src, dst) == nullptr;
}

void set_body_defaults(Genome& g, Rng& rng) {
    g.size = std::clamp(1.0f + rng.normal() * 0.05f, 0.5f, 2.0f);
    g.speed = std::clamp(1.0f + rng.normal() * 0.05f, 0.4f, 2.0f);
    g.vision = std::clamp(14.0f + rng.normal() * 1.0f, 6.0f, 24.0f);
    g.hue = rng.uniform();
    for (auto& t : g.kin_tag) t = rng.normal() * 10.0f;  // unrelated to everyone
    g.coat = std::clamp(0.3f + rng.normal() * 0.05f, 0.0f, 1.5f);
    g.diet = std::clamp(0.2f + rng.normal() * 0.05f, 0.0f, 1.0f);
    g.fov = std::clamp(2.4f * (1.0f + rng.normal() * 0.05f), 0.8f, 4.5f);
}

// Keeps only hidden neurons that some link still touches.
void prune_orphans(Genome& g) {
    int keep = 0;
    for (int j = 0; j < g.hidden; ++j) {
        const uint32_t id = g.nodes[static_cast<size_t>(j)].id;
        bool used = false;
        for (int k = 0; k < g.n_links && !used; ++k) used = g.links[static_cast<size_t>(k)].src == id || g.links[static_cast<size_t>(k)].dst == id;
        if (used) g.nodes[static_cast<size_t>(keep++)] = g.nodes[static_cast<size_t>(j)];
    }
    for (int j = keep; j < g.hidden; ++j) g.nodes[static_cast<size_t>(j)] = NodeGene{};
    g.hidden = keep;
}

}  // namespace

// ---------------------------------------------------------------------------
// Editing
// ---------------------------------------------------------------------------

int Genome::node_index(uint32_t id) const {
    int lo = 0, hi = hidden;
    while (lo < hi) {
        const int m = (lo + hi) / 2;
        const uint32_t v = nodes[static_cast<size_t>(m)].id;
        if (v == id) return m;
        if (v < id) lo = m + 1; else hi = m;
    }
    return -1;
}

const LinkGene* Genome::find_link(uint32_t src, uint32_t dst) const {
    const uint64_t key = (static_cast<uint64_t>(dst) << 32) | src;
    int lo = 0, hi = n_links;
    while (lo < hi) {
        const int m = (lo + hi) / 2;
        const uint64_t v = links[static_cast<size_t>(m)].key();
        if (v == key) return &links[static_cast<size_t>(m)];
        if (v < key) lo = m + 1; else hi = m;
    }
    return nullptr;
}

void Genome::index() {
    hidden = std::clamp(hidden, 0, kMaxHidden);
    n_links = std::clamp(n_links, 0, kMaxLinks);
    // Nodes: sorted by id, valid ids only, no duplicates.
    std::sort(nodes.begin(), nodes.begin() + hidden, [](const NodeGene& a, const NodeGene& b) { return a.id < b.id; });
    int nn = 0;
    for (int j = 0; j < hidden; ++j) {
        const NodeGene& n = nodes[static_cast<size_t>(j)];
        if (!is_hidden_id(n.id) || (nn > 0 && nodes[static_cast<size_t>(nn - 1)].id == n.id)) continue;
        NodeGene v = n;
        if (!(v.leak > 0.0f) || v.leak > 1.0f) v.leak = 1.0f;
        nodes[static_cast<size_t>(nn++)] = v;
    }
    for (int j = nn; j < kMaxHidden; ++j) nodes[static_cast<size_t>(j)] = NodeGene{};
    hidden = nn;
    // Links: sorted by key, ends that exist, no duplicates.
    std::sort(links.begin(), links.begin() + n_links, [](const LinkGene& a, const LinkGene& b) { return a.key() < b.key(); });
    int nl = 0;
    for (int k = 0; k < n_links; ++k) {
        LinkGene l = links[static_cast<size_t>(k)];
        if (nl > 0 && links[static_cast<size_t>(nl - 1)].key() == l.key()) continue;
        if (is_input_id(l.src)) {
            if (l.src >= static_cast<uint32_t>(kUsedInputs)) continue;
            l.s = static_cast<uint16_t>(l.src);
        } else if (is_hidden_id(l.src)) {
            const int j = node_index(l.src);
            if (j < 0) continue;
            l.s = static_cast<uint16_t>(kInputs + j);
        } else {
            continue;  // outputs are never sources
        }
        if (is_output_id(l.dst)) {
            l.d = static_cast<uint16_t>(kMaxHidden + static_cast<int>(l.dst - kOutputId0));
        } else if (is_hidden_id(l.dst)) {
            const int j = node_index(l.dst);
            if (j < 0) continue;
            l.d = static_cast<uint16_t>(j);
        } else {
            continue;  // senses are never targets
        }
        if (!std::isfinite(l.w)) l.w = 0.0f;
        links[static_cast<size_t>(nl++)] = l;
    }
    for (int k = nl; k < kMaxLinks; ++k) links[static_cast<size_t>(k)] = LinkGene{};
    n_links = nl;
}

bool Genome::set_link(uint32_t src, uint32_t dst, float w) {
    const bool src_ok = (is_input_id(src) && src < static_cast<uint32_t>(kUsedInputs)) || (is_hidden_id(src) && node_index(src) >= 0);
    const bool dst_ok = is_output_id(dst) || (is_hidden_id(dst) && node_index(dst) >= 0);
    if (!src_ok || !dst_ok) return false;
    for (int k = 0; k < n_links; ++k) {
        auto& l = links[static_cast<size_t>(k)];
        if (l.src == src && l.dst == dst) { l.w = w; return true; }
    }
    if (n_links >= kMaxLinks) return false;
    LinkGene l;
    l.src = src;
    l.dst = dst;
    l.w = w;
    links[static_cast<size_t>(n_links++)] = l;
    index();
    return true;
}

bool Genome::remove_link(uint32_t src, uint32_t dst) {
    for (int k = 0; k < n_links; ++k) {
        if (links[static_cast<size_t>(k)].src != src || links[static_cast<size_t>(k)].dst != dst) continue;
        for (int m = k; m + 1 < n_links; ++m) links[static_cast<size_t>(m)] = links[static_cast<size_t>(m + 1)];
        --n_links;
        index();
        return true;
    }
    return false;
}

int Genome::add_node(uint32_t id, float bias, float leak) {
    if (!is_hidden_id(id) || hidden >= kMaxHidden) return -1;
    if (const int j = node_index(id); j >= 0) return j;
    NodeGene n;
    n.id = id;
    n.bias = bias;
    n.leak = leak;
    nodes[static_cast<size_t>(hidden++)] = n;
    index();
    return node_index(id);
}

uint32_t Genome::max_node_id() const {
    return hidden > 0 ? nodes[static_cast<size_t>(hidden - 1)].id : kHiddenId0 - 1;
}

int Genome::output_links() const {
    int n = 0;
    for (int k = 0; k < n_links; ++k) n += links[static_cast<size_t>(k)].to_output();
    return n;
}

// ---------------------------------------------------------------------------
// Evolution
// ---------------------------------------------------------------------------

Genome Genome::random(Rng& rng, const Config& cfg, uint32_t& next_node) {
    Genome g;
    set_body_defaults(g, rng);
    const int nh = std::clamp(cfg.founder_hidden, 0, kMaxHidden);
    for (int j = 0; j < nh; ++j) {
        NodeGene n;
        n.id = next_node++;
        n.bias = rng.normal() * 0.3f;
        n.leak = new_leak(rng);
        g.nodes[static_cast<size_t>(g.hidden++)] = n;
    }
    for (auto& b : g.b_out) b = rng.normal() * cfg.founder_bias_sigma;
    const int lo = std::max(0, cfg.founder_links_min), hi = std::max(lo, cfg.founder_links_max);
    const int want = std::min(kMaxLinks, lo + rng.below(hi - lo + 1));
    // Uniform over every possible (source, target) pair: draw until enough
    // distinct ones are found (there are about a thousand to choose from).
    for (int tries = 0; g.n_links < want && tries < 20 * want + 100; ++tries) {
        uint32_t src = 0, dst = 0;
        bool fresh = true;
        {
            const int n_in = sense_count(cfg);
            const int ns = n_in + g.hidden, nd = g.hidden + kOutputs;
            const int a = rng.below(ns), b = rng.below(nd);
            src = a < n_in ? input_id(a) : g.nodes[static_cast<size_t>(a - n_in)].id;
            dst = b < g.hidden ? g.nodes[static_cast<size_t>(b)].id : output_id(b - g.hidden);
            for (int k = 0; k < g.n_links && fresh; ++k)
                fresh = !(g.links[static_cast<size_t>(k)].src == src && g.links[static_cast<size_t>(k)].dst == dst);
        }
        const float w = rng.normal() * cfg.founder_weight_sigma;
        if (!fresh) continue;
        LinkGene l;
        l.src = src;
        l.dst = dst;
        l.w = clamp_w(w);
        g.links[static_cast<size_t>(g.n_links++)] = l;
    }
    g.index();
    return g;
}

Genome Genome::random(Rng& rng) {
    static const Config cfg{};
    uint32_t next = kHiddenId0;
    return random(rng, cfg, next);
}

Genome Genome::cross(const Genome& a, const Genome& b, Rng& rng, float keep_disjoint) {
    Genome c = a;
    // Links: walk both sorted lists together.
    c.n_links = 0;
    int i = 0, j = 0;
    auto push = [&](const LinkGene& l) {
        if (c.n_links < kMaxLinks) c.links[static_cast<size_t>(c.n_links++)] = l;
    };
    while (i < a.n_links || j < b.n_links) {
        const uint64_t ka = i < a.n_links ? a.links[static_cast<size_t>(i)].key() : ~0ull;
        const uint64_t kb = j < b.n_links ? b.links[static_cast<size_t>(j)].key() : ~0ull;
        if (ka == kb) {
            push(rng.chance(0.5f) ? b.links[static_cast<size_t>(j)] : a.links[static_cast<size_t>(i)]);
            ++i;
            ++j;
        } else if (ka < kb) {
            if (rng.chance(keep_disjoint)) push(a.links[static_cast<size_t>(i)]);
            ++i;
        } else {
            if (rng.chance(keep_disjoint)) push(b.links[static_cast<size_t>(j)]);
            ++j;
        }
    }
    // Hidden neurons: those the kept links touch, lined up by id.
    c.hidden = 0;
    i = j = 0;
    while (i < a.hidden || j < b.hidden) {
        const uint32_t ia = i < a.hidden ? a.nodes[static_cast<size_t>(i)].id : ~0u;
        const uint32_t ib = j < b.hidden ? b.nodes[static_cast<size_t>(j)].id : ~0u;
        NodeGene n;
        if (ia == ib) {
            n = rng.chance(0.5f) ? b.nodes[static_cast<size_t>(j)] : a.nodes[static_cast<size_t>(i)];
            ++i;
            ++j;
        } else if (ia < ib) {
            n = a.nodes[static_cast<size_t>(i++)];
        } else {
            n = b.nodes[static_cast<size_t>(j++)];
        }
        bool used = false;
        for (int k = 0; k < c.n_links && !used; ++k) used = c.links[static_cast<size_t>(k)].src == n.id || c.links[static_cast<size_t>(k)].dst == n.id;
        if (used && c.hidden < kMaxHidden) c.nodes[static_cast<size_t>(c.hidden++)] = n;
    }
    for (int o = 0; o < kOutputs; ++o)
        if (rng.chance(0.5f)) c.b_out[static_cast<size_t>(o)] = b.b_out[static_cast<size_t>(o)];
    if (rng.chance(0.5f)) c.size = b.size;
    if (rng.chance(0.5f)) c.speed = b.speed;
    if (rng.chance(0.5f)) c.vision = b.vision;
    if (rng.chance(0.5f)) c.hue = b.hue;
    if (rng.chance(0.5f)) c.coat = b.coat;
    if (rng.chance(0.5f)) c.diet = b.diet;
    if (rng.chance(0.5f)) c.plasticity = b.plasticity;
    if (rng.chance(0.5f)) c.fov = b.fov;
    for (size_t k = 0; k < c.kin_tag.size(); ++k) c.kin_tag[k] = 0.5f * (a.kin_tag[k] + b.kin_tag[k]);
    c.index();  // drops links to a neuron that did not fit
    return c;
}

Genome Genome::mutated(Rng& rng, const Config& cfg, uint32_t& next_node) const {
    Genome c = *this;
    const float p = cfg.mut_link_prob, sigma = cfg.mut_weight_sigma, reset = cfg.mut_weight_reset_prob;
    for (int k = 0; k < c.n_links; ++k) mutate_value(c.links[static_cast<size_t>(k)].w, rng, p, sigma, reset);
    // Time constants drift in log space (an instant neuron can slow down, a
    // slow one can speed up), never slower than leak_slowest_s.
    const float slowest = 1.0f / std::max(1.0f, cfg.leak_slowest_s * cfg.ticks_per_second);
    for (int j = 0; j < c.hidden; ++j) {
        auto& n = c.nodes[static_cast<size_t>(j)];
        mutate_value(n.bias, rng, p, sigma, reset);
        if (rng.chance(cfg.mut_weight_prob)) n.leak = std::clamp(n.leak * std::exp(rng.normal() * cfg.mut_leak_sigma), slowest, 1.0f);
    }
    for (auto& b : c.b_out) mutate_value(b, rng, p, sigma, reset);

    // Structure.
    if (rng.chance(cfg.mut_add_link_prob) && c.n_links < kMaxLinks) {
        uint32_t src = 0, dst = 0;
        if (random_link(c, rng, sense_count(cfg), src, dst)) c.set_link(src, dst, clamp_w(rng.normal() * cfg.mut_new_link_sigma));
    }
    if (rng.chance(cfg.mut_split_prob) && c.n_links > 0 && c.hidden < kMaxHidden && c.n_links < kMaxLinks) {
        // A new neuron in the middle of a link: in at weight 1, out at the
        // old weight, so the child acts much like the parent at first.
        const LinkGene old = c.links[static_cast<size_t>(rng.below(c.n_links))];
        const uint32_t id = next_node++;
        const float leak = new_leak(rng);
        c.remove_link(old.src, old.dst);
        c.add_node(id, 0.0f, leak);
        c.set_link(old.src, id, 1.0f);
        c.set_link(id, old.dst, old.w);
    }
    if (rng.chance(cfg.mut_drop_link_prob) && c.n_links > 0) {
        const LinkGene old = c.links[static_cast<size_t>(rng.below(c.n_links))];
        c.remove_link(old.src, old.dst);
    }
    prune_orphans(c);
    c.index();

    c.size = mutate_gene(size, rng, cfg.mut_body_sigma, 0.5f, 2.0f);
    c.speed = mutate_gene(speed, rng, cfg.mut_body_sigma, 0.4f, 2.0f);
    c.vision = mutate_gene(vision, rng, cfg.mut_body_sigma, 6.0f, 24.0f);
    c.hue = hue + rng.normal() * 0.02f;
    c.hue -= std::floor(c.hue);
    for (auto& t : c.kin_tag) t += rng.normal() * 0.1f;
    c.coat = std::clamp(coat + rng.normal() * cfg.mut_body_sigma * 0.5f, 0.0f, 1.5f);
    c.diet = std::clamp(diet + rng.normal() * cfg.mut_body_sigma * 0.5f, 0.0f, 1.0f);
    c.plasticity = std::clamp(plasticity + rng.normal() * cfg.mut_body_sigma * 2.0f, 0.0f, 4.0f);
    c.fov = mutate_gene(fov, rng, cfg.mut_body_sigma, cfg.fov_min, cfg.fov_max);
    return c;
}

float Genome::distance(const Genome& o) const {
    // Links: the share the two do not share (NEAT's disjoint + excess) and
    // the mean weight difference over those they do.
    int i = 0, j = 0, apart = 0, shared = 0;
    double wdiff = 0.0;
    while (i < n_links || j < o.n_links) {
        const uint64_t ka = i < n_links ? links[static_cast<size_t>(i)].key() : ~0ull;
        const uint64_t kb = j < o.n_links ? o.links[static_cast<size_t>(j)].key() : ~0ull;
        if (ka == kb) {
            wdiff += std::fabs(links[static_cast<size_t>(i)].w - o.links[static_cast<size_t>(j)].w);
            ++shared;
            ++i;
            ++j;
        } else if (ka < kb) {
            ++apart;
            ++i;
        } else {
            ++apart;
            ++j;
        }
    }
    const float topo = static_cast<float>(apart) / static_cast<float>(std::max({n_links, o.n_links, 1}));
    const float weights = shared ? static_cast<float>(wdiff / shared) : 0.0f;
    float bias = 0.0f;
    for (size_t k = 0; k < b_out.size(); ++k) bias += std::fabs(b_out[k] - o.b_out[k]);
    bias /= static_cast<float>(b_out.size());
    const float body = (std::fabs(size - o.size) + std::fabs(speed - o.speed) + 0.1f * std::fabs(vision - o.vision) +
                        std::fabs(coat - o.coat) + std::fabs(diet - o.diet) + 0.25f * std::fabs(plasticity - o.plasticity) +
                        0.25f * std::fabs(fov - o.fov)) / 7.0f;
    return topo + 0.4f * weights + 0.2f * bias + body;
}

float Genome::kinship(const Genome& o) const {
    float d2 = 0.0f;
    for (size_t i = 0; i < kin_tag.size(); ++i) d2 += (kin_tag[i] - o.kin_tag[i]) * (kin_tag[i] - o.kin_tag[i]);
    return std::exp(-d2 / (2.0f * 0.35f * 0.35f));
}

}  // namespace veldt
