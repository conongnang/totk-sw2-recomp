// TotK's per-object motion: what is kept of a frame's draws, and which of the frame before's draws each of them is (the renderer's
// side: vk_totk_motion.cpp; the vertex shaders: totk_motion_spirv.h). No Vulkan here: tests/test_totk_motion.py.
//
// A frame's solid scene draws whose position reads more than the camera are kept as shots: the draw's identity (its program,
// indices and vertices), and the bytes of the uniform blocks its position reads, as the draw read them. The next frame's shots pair
// with them: the same identity, the nearest place (dlss_actor.h pair_by_place). A pair whose moving blocks are the same bytes
// stands still and keeps the camera's motion, as does a shot with no pair.
//
// The method and the rule of similar() are TotK Recomp's (runtime/vk_exec_draw.c vk_mvobj_*, mo_similar), Copyright (c) 2026
// Valiantsin Dzerakh, MIT (LICENSE-MIT); there the frame before's block is found by its address, here by the draw it belongs to.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "dlss_actor.h"
#include "totk_motion_spirv.h"

namespace totk_motion {

constexpr size_t kFrameBytes = 16u << 20;   // (a frame's blocks: past it, the frame's later draws keep the camera's motion)
constexpr size_t kFrameShots = 4096;       // (a frame's draws kept: TotK's G-buffer has 1,900 to 3,700)
constexpr size_t kFrameDrawn = 512;        // (and drawn again)
constexpr uint32_t kBlockBytes = 65536;
constexpr uint32_t kAlign = 256;           // (a block's start: the largest uniform buffer alignment Vulkan allows)

struct Block {
    uint32_t at = 0, size = 0;   // in Frame::bytes; size 0: none
};

struct Shot {
    uint64_t model = 0;      // the draw's identity, the same from frame to frame
    uint32_t banks = 0;      // what its position reads (totk_motion_spirv.h Variant::banks)
    Block block[kBanks];
    dlss_actor::Placed place{};   // where it is, and which draw of its identity
};

struct Frame {
    uint64_t no = 0;
    std::vector<uint8_t> bytes;
    std::vector<Shot> shots;
    std::unordered_map<uint64_t, int> nth;   // draws of an identity so far
    struct Known { uint64_t addr, stamp; Block block; };
    std::unordered_map<uint64_t, Known> known;   // blocks already kept, by address and size: a model's parts share theirs
    uint32_t left_out = 0;                       // draws there was no room for

    void begin(uint64_t frame) {
        no = frame, left_out = 0;
        bytes.clear(), shots.clear(), nth.clear(), known.clear();
    }
    /// A block's bytes kept: read(dst) fills them. stamp: changes when the bytes at an address may have (the same block bound
    /// for many draws is read once). size 0 when there is no room or read says no
    template <class Read>
    Block keep(uint64_t addr, uint32_t size, uint64_t stamp, Read&& read) {
        size = std::min(size, kBlockBytes);
        if (!size) return {};
        const uint64_t key = (addr ^ (uint64_t)size << 44) * 0x9E3779B97F4A7C15ull;
        const auto it = known.find(key);
        if (it != known.end() && it->second.addr == addr && it->second.block.size == size && it->second.stamp == stamp) return it->second.block;
        const size_t at = (bytes.size() + kAlign - 1) & ~(size_t)(kAlign - 1);
        if (at + size > kFrameBytes) return {};
        const size_t was = bytes.size();
        bytes.resize(at + size);
        if (!read(bytes.data() + at)) {
            bytes.resize(was);
            return {};
        }
        const Block b{(uint32_t)at, size};
        known[key] = {addr, stamp, b};
        return b;
    }
    const uint8_t* data(const Block& b) const { return bytes.data() + b.at; }
};

/// The place of an object from its blocks: the place block's (c7: a 3 x 4 matrix, rows first), and the mean of its bones'
/// translations (c5: such matrices one after another; the first 64). Either may be the one that holds where it is; the sum
/// tells two copies apart whichever does. What is not finite counts as 0
inline void place_of_blocks(const uint8_t* place, uint32_t place_size, const uint8_t* bones, uint32_t bones_size, float out[3]) {
    double sum[3] = {0, 0, 0};
    if (place && place_size >= 48) {
        float m[12];
        std::memcpy(m, place, sizeof m);
        for (int c = 0; c < 3; c++)
            if (std::isfinite(m[c * 4 + 3])) sum[c] += m[c * 4 + 3];
    }
    const uint32_t n = bones ? std::min(bones_size / 48, 64u) : 0;
    double mean[3] = {0, 0, 0};
    uint32_t used = 0;
    for (uint32_t b = 0; b < n; b++) {
        float m[12];
        std::memcpy(m, bones + (size_t)b * 48, sizeof m);
        if (!std::isfinite(m[3]) || !std::isfinite(m[7]) || !std::isfinite(m[11])) continue;
        mean[0] += m[3], mean[1] += m[7], mean[2] += m[11], used++;
    }
    for (int c = 0; c < 3; c++) out[c] = (float)(sum[c] + (used ? mean[c] / used : 0.0));
}

/// Whether old is cur a little changed or the same: every pair of floats within 10 %, that taken as 1.0 at the least and 4.0 at
/// the most (world positions are in the thousands, and nothing moves 4 units in a frame). Words that are not both normal floats
/// are integers or next to nothing, and are not compared
inline bool similar(const uint8_t* cur, const uint8_t* old, uint32_t n, bool* changed) {
    *changed = std::memcmp(cur, old, n) != 0;
    if (!*changed) return true;
    for (uint32_t w = 0; w + 4 <= n; w += 4) {
        uint32_t x, y;
        std::memcpy(&x, cur + w, 4), std::memcpy(&y, old + w, 4);
        if (x == y) continue;
        const uint32_t ex = x >> 23 & 0xff, ey = y >> 23 & 0xff;
        if (!ex || ex == 0xff || !ey || ey == 0xff) continue;
        float fx, fy;
        std::memcpy(&fx, &x, 4), std::memcpy(&fy, &y, 4);
        if (std::fabs(fx - fy) > std::clamp(0.1f * std::fabs(fy), 1.0f, 4.0f)) return false;
    }
    return true;
}

enum class Found : uint8_t {
    Moved,   // drawn again: a moving block differs from the frame before's a little
    Still,   // its blocks are the same bytes: the camera's motion is right
    New,     // nothing of its identity near enough the frame before
    Other,   // a pair whose blocks differ too much to be the same object's
};
struct Pair {
    Found found = Found::New;
    int then = -1;
};

/// Each of now's shots against then's. reach: how far a copy may have moved (dlss_actor.h pair_by_place)
inline std::vector<Pair> pair_frames(const Frame& now, const Frame& then, float reach) {
    // (a thousand models a frame, nearly each of one copy: the copies are chained by index, and a model of one copy in both
    // frames is paired without a list made for it)
    struct Model {
        uint64_t model;
        int now = -1, then = -1;   // (its first copy in each frame; the others follow in next_now and next_then)
        uint32_t n_now = 0, n_then = 0;
    };
    std::vector<Pair> out(now.shots.size());
    std::vector<int> next_now(now.shots.size(), -1), next_then(then.shots.size(), -1);
    std::vector<Model> models;
    models.reserve(now.shots.size());
    size_t slots = 16;
    while (slots < now.shots.size() * 2) slots *= 2;
    std::vector<int> table(slots, -1);   // (open addressing, at most half full: an index into models)
    const auto slot_of = [&](uint64_t model) {
        size_t at = (size_t)((model * 0x9E3779B97F4A7C15ull) >> 32) & (slots - 1);
        while (table[at] >= 0 && models[(size_t)table[at]].model != model) at = (at + 1) & (slots - 1);
        return at;
    };
    // (from the last to the first, each put in front: the chains are in the draws' order)
    for (size_t i = now.shots.size(); i-- > 0;) {
        int& at = table[slot_of(now.shots[i].model)];
        if (at < 0) at = (int)models.size(), models.push_back({now.shots[i].model});
        Model& c = models[(size_t)at];
        next_now[i] = c.now, c.now = (int)i, c.n_now++;
    }
    for (size_t i = then.shots.size(); i-- > 0;)
        if (const int at = table[slot_of(then.shots[i].model)]; at >= 0) {
            Model& c = models[(size_t)at];
            next_then[i] = c.then, c.then = (int)i, c.n_then++;
        }
    const auto pair = [&](int i, int j) {
        Pair& p = out[(size_t)i];
        p.then = j;
        const Shot& x = now.shots[(size_t)i];
        const Shot& y = then.shots[(size_t)j];
        p.found = Found::Still;
        for (uint32_t b = 0; b < kBanks && p.found != Found::Other; b++) {
            if (!(x.banks & kMovingBanks & ~(1u << kCamera) & 1u << b)) continue;
            bool changed = false;
            if (x.block[b].size != y.block[b].size ||
                !similar(now.data(x.block[b]), then.data(y.block[b]), x.block[b].size, &changed))
                p.found = Found::Other;
            else if (changed) p.found = Found::Moved;
        }
    };
    std::vector<dlss_actor::Placed> places_now, places_then;
    std::vector<int> at_now, at_then;
    for (const Model& c : models) {
        // (many copies, a field of one plant: every pair of them would be looked at. They keep the camera's motion)
        if (!c.n_then || (size_t)c.n_now * c.n_then > 128 * 128) continue;
        if (c.n_now == 1 && c.n_then == 1) {   // (what pair_by_place says of one copy and one: within the reach or not)
            double d = 0.0;
            for (int k = 0; k < 3; k++) {
                const double e = (double)now.shots[(size_t)c.now].place.place[k] - (double)then.shots[(size_t)c.then].place.place[k];
                d += e * e;
            }
            if (std::isfinite(d) && d <= (double)reach * (double)reach) pair(c.now, c.then);
            continue;
        }
        places_now.clear(), places_then.clear(), at_now.clear(), at_then.clear();
        for (int i = c.now; i >= 0; i = next_now[(size_t)i]) places_now.push_back(now.shots[(size_t)i].place), at_now.push_back(i);
        for (int i = c.then; i >= 0; i = next_then[(size_t)i]) places_then.push_back(then.shots[(size_t)i].place), at_then.push_back(i);
        const std::vector<int> pairs = dlss_actor::pair_by_place(places_now, places_then, reach);
        for (size_t a = 0; a < pairs.size(); a++)
            if (pairs[a] >= 0) pair(at_now[a], at_then[(size_t)pairs[a]]);
    }
    return out;
}

}   // namespace totk_motion
