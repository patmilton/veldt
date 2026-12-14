#pragma once
// Tagged binary records (save format v23).
//
// A record is a list of named fields: [u8 name length][name][u32 byte
// length][payload], ended by a zero name length. A reader looks fields up by
// name, so fields can be added, dropped or reordered between versions: a
// missing field keeps its default, an unknown one is skipped. Plain structs
// are stored with their element size and read by prefix copy into a
// default-constructed value, so fields appended at the END of a struct load
// at their defaults from older saves.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "veldt/brain.hpp"
#include "veldt/genome.hpp"

namespace veldt::serial {

class Out {
public:
    std::string buf;
    void bytes(const void* p, size_t n) { buf.append(static_cast<const char*>(p), n); }
    template <class T>
    void put(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        bytes(&v, sizeof v);
    }
};

class In {
public:
    In() = default;
    In(const char* p, size_t n) : p_(p), n_(n) {}
    bool bytes(void* dst, size_t n) {
        if (n > n_ - pos_) { ok_ = false; return false; }
        std::memcpy(dst, p_ + pos_, n);
        pos_ += n;
        return true;
    }
    template <class T>
    bool get(T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        return bytes(&v, sizeof v);
    }
    // A view of the next n bytes, consumed.
    bool view(size_t n, In& out) {
        if (n > n_ - pos_) { ok_ = false; return false; }
        out = In(p_ + pos_, n);
        pos_ += n;
        return true;
    }
    size_t left() const { return n_ - pos_; }
    const char* here() const { return p_ + pos_; }
    bool ok() const { return ok_; }

private:
    const char* p_ = nullptr;
    size_t n_ = 0;
    size_t pos_ = 0;
    bool ok_ = true;
};

// --- Tagged record ------------------------------------------------------------

class RecordOut {
public:
    explicit RecordOut(Out& o) : o_(o) {}
    void field(std::string_view name, const void* p, size_t n) {
        o_.put(static_cast<uint8_t>(name.size()));
        o_.bytes(name.data(), name.size());
        o_.put(static_cast<uint32_t>(n));
        o_.bytes(p, n);
    }
    template <class T>
    void value(std::string_view name, const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        field(name, &v, sizeof v);
    }
    template <class T>
    void array(std::string_view name, const T* p, size_t count) {
        static_assert(std::is_trivially_copyable_v<T>);
        field(name, p, sizeof(T) * count);
    }
    void end() { o_.put(static_cast<uint8_t>(0)); }

private:
    Out& o_;
};

class RecordIn {
public:
    bool parse(In& in) {
        for (;;) {
            uint8_t len = 0;
            if (!in.get(len)) return false;
            if (len == 0) return true;
            std::string_view name(in.here(), std::min<size_t>(len, in.left()));
            In skip;
            if (!in.view(len, skip)) return false;
            uint32_t n = 0;
            if (!in.get(n)) return false;
            In body;
            if (!in.view(n, body)) return false;
            fields_.push_back({name, body});
        }
    }
    const In* find(std::string_view name) const {
        for (const auto& f : fields_)
            if (f.name == name) return &f.body;
        return nullptr;
    }
    // Copies a field into v if present with exactly the right size.
    template <class T>
    void value(std::string_view name, T& v) const {
        if (const In* f = find(name); f && f->left() == sizeof(T)) std::memcpy(&v, f->here(), sizeof(T));
    }
    // Copies up to max elements; returns how many were there.
    template <class T>
    size_t array(std::string_view name, T* p, size_t max) const {
        const In* f = find(name);
        if (!f) return 0;
        const size_t n = std::min(max, f->left() / sizeof(T));
        if (n) std::memcpy(p, f->here(), sizeof(T) * n);
        return f->left() / sizeof(T);
    }

private:
    struct Field {
        std::string_view name;
        In body;
    };
    std::vector<Field> fields_;
};

// --- Plain structs by prefix copy ------------------------------------------------

template <class T>
void pod(Out& o, const T& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    o.put(static_cast<uint32_t>(sizeof(T)));
    o.put(v);
}

template <class T>
bool pod(In& in, T& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    uint32_t size = 0;
    if (!in.get(size)) return false;
    In body;
    if (!in.view(size, body)) return false;
    v = T{};
    std::memcpy(static_cast<void*>(&v), body.here(), std::min<size_t>(size, sizeof(T)));
    return true;
}

template <class T>
void pod_vec(Out& o, const std::vector<T>& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    o.put(static_cast<uint32_t>(sizeof(T)));
    o.put(static_cast<uint64_t>(v.size()));
    if (!v.empty()) o.bytes(v.data(), sizeof(T) * v.size());
}

template <class T>
bool pod_vec(In& in, std::vector<T>& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    uint32_t size = 0;
    uint64_t n = 0;
    if (!in.get(size) || !in.get(n) || size == 0 || n > (1ull << 28) || n * size > in.left()) return false;
    v.assign(static_cast<size_t>(n), T{});
    const size_t take = std::min<size_t>(size, sizeof(T));
    for (size_t i = 0; i < v.size(); ++i) {
        std::memcpy(static_cast<void*>(&v[i]), in.here(), take);
        In skip;
        in.view(size, skip);
    }
    return in.ok();
}

// --- Genomes and brains -------------------------------------------------------------

struct LinkRecord {
    uint32_t src = 0;
    uint32_t dst = 0;
    float w = 0.0f;
};

inline void genome(Out& o, const Genome& g) {
    Out body;
    RecordOut r(body);
    r.value("size", g.size);
    r.value("speed", g.speed);
    r.value("vision", g.vision);
    r.value("hue", g.hue);
    r.array("kin", g.kin_tag.data(), g.kin_tag.size());
    r.value("coat", g.coat);
    r.value("diet", g.diet);
    r.value("plasticity", g.plasticity);
    r.value("fov", g.fov);
    r.array("b_out", g.b_out.data(), g.b_out.size());
    r.array("nodes", g.nodes.data(), static_cast<size_t>(g.hidden));
    std::vector<LinkRecord> links(static_cast<size_t>(g.n_links));
    for (int k = 0; k < g.n_links; ++k) {
        const auto& l = g.links[static_cast<size_t>(k)];
        links[static_cast<size_t>(k)] = {l.src, l.dst, l.w};
    }
    r.array("links", links.data(), links.size());
    r.end();
    o.put(static_cast<uint32_t>(body.buf.size()));
    o.bytes(body.buf.data(), body.buf.size());
}

inline bool genome(In& in, Genome& g) {
    uint32_t n = 0;
    In body;
    if (!in.get(n) || !in.view(n, body)) return false;
    RecordIn r;
    if (!r.parse(body)) return false;
    g = Genome{};
    r.value("size", g.size);
    r.value("speed", g.speed);
    r.value("vision", g.vision);
    r.value("hue", g.hue);
    r.array("kin", g.kin_tag.data(), g.kin_tag.size());
    r.value("coat", g.coat);
    r.value("diet", g.diet);
    r.value("plasticity", g.plasticity);
    r.value("fov", g.fov);
    r.array("b_out", g.b_out.data(), g.b_out.size());
    g.hidden = static_cast<int>(std::min<size_t>(kMaxHidden, r.array("nodes", g.nodes.data(), kMaxHidden)));
    std::vector<LinkRecord> links(kMaxLinks);
    const size_t nl = std::min<size_t>(kMaxLinks, r.array("links", links.data(), links.size()));
    g.n_links = static_cast<int>(nl);
    for (size_t k = 0; k < nl; ++k) {
        auto& l = g.links[k];
        l.src = links[k].src;
        l.dst = links[k].dst;
        l.w = links[k].w;
    }
    g.index();
    return true;
}

inline void brain(Out& o, const Brain& b, const Genome& g) {
    Out body;
    RecordOut r(body);
    r.array("h", b.h.data(), static_cast<size_t>(g.hidden));
    r.array("raw", b.raw.data(), b.raw.size());
    // Per link, in the genome's link order (which the genome record restores).
    r.array("dw", b.dw.data(), static_cast<size_t>(g.n_links));
    r.array("e", b.e.data(), static_cast<size_t>(g.n_links));
    r.array("dw_b", b.dw_b.data(), b.dw_b.size());
    r.array("e_b", b.e_b.data(), b.e_b.size());
    r.array("x", b.x.data(), b.x.size());
    r.value("pleasure", b.pleasure);
    r.value("last_health", b.last_health);
    r.array("v_wh", b.v_w.data(), kMaxHidden);
    r.array("v_wx", b.v_w.data() + kMaxHidden, kInputs);
    r.array("v_eh", b.v_e.data(), kMaxHidden);
    r.array("v_ex", b.v_e.data() + kMaxHidden, kInputs);
    r.value("v_prev", b.v_prev);
    r.value("delta", b.delta);
    // v23 Stage 2.
    r.value("td_var", b.td_var);
    r.array("fprev_h", b.fprev.data(), kMaxHidden);
    r.array("fprev_x", b.fprev.data() + kMaxHidden, kInputs);
    r.value("critic_ready", b.critic_ready);
    if (b.critic_ready) {
        // Per unit, split into the neuron part and the sense part (like v_w).
        std::vector<float> wh, wx, eh, ex;
        for (int k = 0; k < kCriticUnits; ++k) {
            const float* w = b.c_w.data() + static_cast<size_t>(k) * kFeatures;
            const float* t = b.c_we.data() + static_cast<size_t>(k) * kFeatures;
            wh.insert(wh.end(), w, w + kMaxHidden);
            wx.insert(wx.end(), w + kMaxHidden, w + kFeatures);
            eh.insert(eh.end(), t, t + kMaxHidden);
            ex.insert(ex.end(), t + kMaxHidden, t + kFeatures);
        }
        r.value("critic_nh", static_cast<int32_t>(kMaxHidden));
        r.value("critic_nx", static_cast<int32_t>(kInputs));
        r.array("c_wh", wh.data(), wh.size());
        r.array("c_wx", wx.data(), wx.size());
        r.array("c_eh", eh.data(), eh.size());
        r.array("c_ex", ex.data(), ex.size());
        r.array("c_b", b.c_b.data(), b.c_b.size());
        r.array("c_be", b.c_be.data(), b.c_be.size());
        r.array("c_v", b.c_v.data(), b.c_v.size());
        r.array("c_ve", b.c_ve.data(), b.c_ve.size());
    }
    r.array("z", b.z.data(), b.z.size());
    r.array("z_try", b.z_try.data(), b.z_try.size());
    r.value("intent_nx", static_cast<int32_t>(kInputs));
    r.array("iw", b.iw.data(), b.iw.size());
    r.array("ie", b.ie.data(), b.ie.size());
    r.array("ib", b.ib.data(), b.ib.size());
    r.array("ibe", b.ibe.data(), b.ibe.size());
    r.value("intent_m", b.intent_m);
    r.value("intent_clock", b.intent_clock);
    {
        // Only the kept moments, each as (slot, moment).
        std::vector<char> ms;
        for (int k = 0; k < kReplaySlots; ++k) {
            const ReplayMoment& mo = b.moments[static_cast<size_t>(k)];
            if (mo.salience <= 0.0f) continue;
            const int32_t slot = k;
            ms.insert(ms.end(), reinterpret_cast<const char*>(&slot), reinterpret_cast<const char*>(&slot) + sizeof slot);
            ms.insert(ms.end(), reinterpret_cast<const char*>(&mo), reinterpret_cast<const char*>(&mo) + sizeof mo);
        }
        r.value("moment_size", static_cast<int32_t>(sizeof(ReplayMoment)));
        r.array("moments", ms.data(), ms.size());
    }
    r.value("replay_clock", b.replay_clock);
    r.value("replays", b.replays);
    r.array("p_w", b.p_w.data(), b.p_w.size());
    r.array("p_in", b.p_in.data(), b.p_in.size());
    r.array("p_from", b.p_from.data(), b.p_from.size());
    r.array("err_fast", b.err_fast.data(), b.err_fast.size());
    r.array("err_slow", b.err_slow.data(), b.err_slow.size());
    r.array("err_var", b.err_var.data(), b.err_var.size());
    r.array("cur_var", b.cur_var.data(), b.cur_var.size());
    r.array("cur_n", b.cur_n.data(), b.cur_n.size());
    r.value("p_ready", b.p_ready);
    r.value("cur_clock", b.cur_clock);
    r.value("curious", b.curious);
    r.end();
    o.put(static_cast<uint32_t>(body.buf.size()));
    o.bytes(body.buf.data(), body.buf.size());
}

inline bool brain(In& in, Brain& b) {
    uint32_t n = 0;
    In body;
    if (!in.get(n) || !in.view(n, body)) return false;
    RecordIn r;
    if (!r.parse(body)) return false;
    b = Brain{};
    r.array("h", b.h.data(), b.h.size());
    r.array("raw", b.raw.data(), b.raw.size());
    r.array("dw", b.dw.data(), b.dw.size());
    r.array("e", b.e.data(), b.e.size());
    r.array("dw_b", b.dw_b.data(), b.dw_b.size());
    r.array("e_b", b.e_b.data(), b.e_b.size());
    r.array("x", b.x.data(), b.x.size());
    r.value("pleasure", b.pleasure);
    r.value("last_health", b.last_health);
    r.array("v_wh", b.v_w.data(), kMaxHidden);
    r.array("v_wx", b.v_w.data() + kMaxHidden, kInputs);
    r.array("v_eh", b.v_e.data(), kMaxHidden);
    r.array("v_ex", b.v_e.data() + kMaxHidden, kInputs);
    r.value("v_prev", b.v_prev);
    r.value("delta", b.delta);
    // v23 Stage 2 (missing in Stage 1 saves: defaults).
    r.value("td_var", b.td_var);
    r.array("fprev_h", b.fprev.data(), kMaxHidden);
    r.array("fprev_x", b.fprev.data() + kMaxHidden, kInputs);
    r.value("critic_ready", b.critic_ready);
    int32_t cnh = 0, cnx = 0;
    r.value("critic_nh", cnh);
    r.value("critic_nx", cnx);
    if (b.critic_ready && cnh == kMaxHidden && cnx == kInputs) {
        std::vector<float> wh(kCriticUnits * kMaxHidden), wx(kCriticUnits * kInputs), eh(wh.size()), ex(wx.size());
        r.array("c_wh", wh.data(), wh.size());
        r.array("c_wx", wx.data(), wx.size());
        r.array("c_eh", eh.data(), eh.size());
        r.array("c_ex", ex.data(), ex.size());
        for (int k = 0; k < kCriticUnits; ++k) {
            float* w = b.c_w.data() + static_cast<size_t>(k) * kFeatures;
            float* t = b.c_we.data() + static_cast<size_t>(k) * kFeatures;
            std::copy_n(wh.data() + k * kMaxHidden, kMaxHidden, w);
            std::copy_n(wx.data() + k * kInputs, kInputs, w + kMaxHidden);
            std::copy_n(eh.data() + k * kMaxHidden, kMaxHidden, t);
            std::copy_n(ex.data() + k * kInputs, kInputs, t + kMaxHidden);
        }
        r.array("c_b", b.c_b.data(), b.c_b.size());
        r.array("c_be", b.c_be.data(), b.c_be.size());
        r.array("c_v", b.c_v.data(), b.c_v.size());
        r.array("c_ve", b.c_ve.data(), b.c_ve.size());
    } else {
        b.critic_ready = 0;  // a different layout starts the critic over
    }
    r.array("z", b.z.data(), b.z.size());
    r.array("z_try", b.z_try.data(), b.z_try.size());
    int32_t inx = 0;
    r.value("intent_nx", inx);
    if (inx == kInputs) {
        r.array("iw", b.iw.data(), b.iw.size());
        r.array("ie", b.ie.data(), b.ie.size());
    }
    r.array("ib", b.ib.data(), b.ib.size());
    r.array("ibe", b.ibe.data(), b.ibe.size());
    r.value("intent_m", b.intent_m);
    r.value("intent_clock", b.intent_clock);
    int32_t msize = 0;
    r.value("moment_size", msize);
    if (msize == static_cast<int32_t>(sizeof(ReplayMoment))) {
        if (const In* f = r.find("moments")) {
            In m = *f;
            int32_t slot = 0;
            ReplayMoment mo;
            while (m.left() >= sizeof slot + sizeof mo && m.get(slot) && m.get(mo))
                if (slot >= 0 && slot < kReplaySlots) b.moments[static_cast<size_t>(slot)] = mo;
        }
    }
    r.value("replay_clock", b.replay_clock);
    r.value("replays", b.replays);
    r.array("p_w", b.p_w.data(), b.p_w.size());
    r.array("p_in", b.p_in.data(), b.p_in.size());
    r.array("p_from", b.p_from.data(), b.p_from.size());
    r.array("err_fast", b.err_fast.data(), b.err_fast.size());
    r.array("err_slow", b.err_slow.data(), b.err_slow.size());
    r.array("err_var", b.err_var.data(), b.err_var.size());
    r.array("cur_var", b.cur_var.data(), b.cur_var.size());
    r.array("cur_n", b.cur_n.data(), b.cur_n.size());
    r.value("p_ready", b.p_ready);
    r.value("cur_clock", b.cur_clock);
    r.value("curious", b.curious);
    return true;
}

}  // namespace veldt::serial
