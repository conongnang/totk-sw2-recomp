// TotK's per-object motion: what is kept of a frame's draws, and which of the frame before's draws each of them is (the renderer's
// side: vk_totk_motion.cpp; the vertex shaders: totk_motion_spirv.h). No Vulkan here: tests/test_totk_motion.py.
//
// A frame's solid scene draws whose position reads more than the camera are kept as shots: the draw's identity (its program,
// indices and vertices), and the bytes of the uniform blocks its position reads, as the draw read them. The next frame's shots pair
// with them: the same identity, the nearest place (dlss_actor.h pair_by_place). A pair whose moving blocks are the same bytes
// stands still and keeps the camera's motion, as does a shot with no pair.
//
// Nearly every draw stands still (at the ledge the game's opening jumps from, 5,400 of 5,500), so that is asked first, as the draw
// is noted (still_in): what stands still needs nothing else kept, and is not paired. The lists and tables are the frame's own and
// are used again, so a frame asks for no memory a draw.
//
// The method and the rule of similar() are TotK Recomp's (runtime/vk_exec_draw.c vk_mvobj_*, mo_similar), Copyright (c) 2026
// Valiantsin Dzerakh, MIT (LICENSE-MIT); there the frame before's block is found by its address, here by the draw it belongs to.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "dlss_actor.h"
#include "totk_motion_spirv.h"

namespace totk_motion {

constexpr size_t kFrameBytes = 16u << 20;   // (a frame's blocks: past it, the frame's later draws keep the camera's motion)
constexpr size_t kFrameShots = 8192;       // (a frame's draws kept: TotK's G-buffer has 1,900 to 3,700, all of Great Sky Island 5,500)
constexpr size_t kFrameDrawn = 512;        // (and drawn again)
constexpr uint32_t kBlockBytes = 65536;
constexpr uint32_t kAlign = 256;           // (a block's start: the largest uniform buffer alignment Vulkan allows)

struct Block {
    uint32_t at = 0, size = 0;   // in Frame::bytes; size 0: none
};

constexpr uint32_t kOwnBanks = kMovingBanks & ~(1u << kCamera);   // (what moves with the object: the camera's block is every draw's)

struct Shot {
    uint64_t model = 0;      // the draw's identity, the same from frame to frame
    uint32_t banks = 0;      // what its position reads (totk_motion_spirv.h Variant::banks)
    int still = -1;          // the frame before's shot it is, not moved (still_in; its other blocks are not kept then); -1: not known
    int more = -1;           // the renderer's notes of it (vk_totk_motion.cpp Again), -1: none
    int next = -1;           // the next shot of its identity (Frame::add)
    Block block[kBanks];
    dlss_actor::Placed place{};   // where it is, and which draw of its identity
};

/// Values by a 64-bit key, emptied at each frame without giving its memory back (open addressing, at most half full)
template <class V>
class Table {
public:
    void clear() {
        n_ = 0;
        if (++round_ == 0) slots_.clear(), round_ = 1;   // (round 0: a slot never used)
    }
    const V* find(uint64_t key) const {
        if (slots_.empty()) return nullptr;
        const Slot& s = slots_[at(key)];
        return s.round == round_ ? &s.value : nullptr;
    }
    /// The key's value, V{} when it is new. Good until the next call
    V& operator[](uint64_t key) {
        if ((n_ + 1) * 2 > slots_.size()) grow();
        Slot& s = slots_[at(key)];
        if (s.round != round_) s = {key, round_, V{}}, n_++;
        return s.value;
    }

private:
    struct Slot {
        uint64_t key = 0;
        uint32_t round = 0;
        V value{};
    };
    std::vector<Slot> slots_;
    size_t n_ = 0;
    uint32_t round_ = 1;

    size_t at(uint64_t key) const {
        const size_t mask = slots_.size() - 1;
        size_t i = (size_t)((key * 0x9E3779B97F4A7C15ull) >> 32) & mask;
        while (slots_[i].round == round_ && slots_[i].key != key) i = (i + 1) & mask;
        return i;
    }
    void grow() {
        std::vector<Slot> old(std::max<size_t>(slots_.size() * 2, 1024));
        old.swap(slots_);
        for (Slot& s : old)
            if (s.round == round_) slots_[at(s.key)] = s;
    }
};

struct Frame {
    uint64_t no = 0;
    std::vector<uint8_t> bytes;
    std::vector<Shot> shots;
    struct Model { int first = -1, last = -1, n = 0; };   // an identity's shots, chained by Shot::next in the draws' order
    Table<Model> models;
    struct Known { uint64_t addr = 0, stamp = 0; Block block; };
    Table<Known> known;       // blocks already kept, by address and size: a model's parts share theirs
    uint32_t left_out = 0;    // draws there was no room for

    void begin(uint64_t frame) {
        no = frame, left_out = 0;
        bytes.clear(), shots.clear(), models.clear(), known.clear();
    }
    /// A shot at the end of the list, the n-th of its identity
    void add(const Shot& x) {
        const int i = (int)shots.size();
        Model& m = models[x.model];
        if (m.last >= 0) shots[(size_t)m.last].next = i;
        else m.first = i;
        m.last = i;
        shots.push_back(x);
        shots.back().place.nth = m.n++, shots.back().next = -1;
    }
    /// A block's bytes kept: read(dst) fills them. stamp: changes when the bytes at an address may have (the same block bound
    /// for many draws is read once). size 0 when there is no room or read says no
    template <class Read>
    Block keep(uint64_t addr, uint32_t size, uint64_t stamp, Read&& read) {
        size = std::min(size, kBlockBytes);
        if (!size) return {};
        const uint64_t key = addr ^ (uint64_t)size << 44;
        const Known* const k = known.find(key);
        if (k && k->addr == addr && k->block.size == size && k->stamp == stamp) return k->block;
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

/// Whether x's blocks that move with it are the same bytes as y's. x of now, y of then
inline bool same_blocks(const Frame& now, const Shot& x, const Frame& then, const Shot& y) {
    for (uint32_t left = x.banks & kOwnBanks; left; left &= left - 1) {
        const uint32_t b = (uint32_t)__builtin_ctz(left);
        const Block &p = x.block[b], &q = y.block[b];
        if (p.size != q.size || (p.size && std::memcmp(now.data(p), then.data(q), p.size))) return false;
    }
    return true;
}

/// The shot of then that x is, when x did not move: one of its identity with the same bytes in the blocks that move with it. -1:
/// none found. x's model, banks and those blocks (kOwnBanks) are set; it is not in now yet. The draws come in much the same order
/// from frame to frame, so the same n-th is looked at first, then the identity's others, a few of them: past those pair_frames says
inline int still_in(const Frame& now, const Shot& x, const Frame& then) {
    const Frame::Model* const was = then.models.find(x.model);
    if (!was) return -1;
    constexpr int kLooks = 16;
    const Frame::Model* const seen = now.models.find(x.model);
    // (the n-th: the one after the last shot's own. Shots of a frame are chained in order, so it is that shot's next)
    int guess = was->first;
    if (seen && seen->last >= 0) {
        const int before = now.shots[(size_t)seen->last].still;
        if (before >= 0 && then.shots[(size_t)before].next >= 0) guess = then.shots[(size_t)before].next;
    }
    if (same_blocks(now, x, then, then.shots[(size_t)guess])) return guess;
    int looks = kLooks;
    for (int j = was->first; j >= 0 && looks > 0; j = then.shots[(size_t)j].next, looks--)
        if (j != guess && same_blocks(now, x, then, then.shots[(size_t)j])) return j;
    return -1;
}

/// Each of now's shots against then's. reach: how far a copy may have moved (dlss_actor.h pair_by_place). What is known to stand
/// still (Shot::still) is taken as it is, and neither it nor the shot it was is given to another
inline std::vector<Pair> pair_frames(const Frame& now, const Frame& then, float reach) {
    std::vector<Pair> out(now.shots.size());
    std::vector<uint8_t> taken(then.shots.size(), 0);
    size_t left = 0;
    for (size_t i = 0; i < now.shots.size(); i++)
        if (const int j = now.shots[i].still; j >= 0) out[i] = {Found::Still, j}, taken[(size_t)j] = 1;
        else left++;
    if (!left) return out;
    const auto pair = [&](int i, int j) {
        Pair& p = out[(size_t)i];
        p.then = j;
        const Shot& x = now.shots[(size_t)i];
        const Shot& y = then.shots[(size_t)j];
        p.found = Found::Still;
        for (uint32_t b = 0; b < kBanks && p.found != Found::Other; b++) {
            if (!(x.banks & kOwnBanks & 1u << b)) continue;
            bool changed = false;
            if (x.block[b].size != y.block[b].size ||
                !similar(now.data(x.block[b]), then.data(y.block[b]), x.block[b].size, &changed))
                p.found = Found::Other;
            else if (changed) p.found = Found::Moved;
        }
    };
    std::vector<dlss_actor::Placed> places_now, places_then;
    std::vector<int> at_now, at_then;
    std::vector<uint8_t> done(now.shots.size(), 0);   // (its identity has been seen to)
    for (size_t first = 0; first < now.shots.size() && left; first++) {
        const Shot& x = now.shots[first];
        if (x.still >= 0 || done[first]) continue;
        places_now.clear(), places_then.clear(), at_now.clear(), at_then.clear();
        for (int i = (int)first; i >= 0; i = now.shots[(size_t)i].next)
            if (now.shots[(size_t)i].still < 0) places_now.push_back(now.shots[(size_t)i].place), at_now.push_back(i), done[(size_t)i] = 1;
        left -= at_now.size();
        const Frame::Model* const was = then.models.find(x.model);
        for (int j = was ? was->first : -1; j >= 0; j = then.shots[(size_t)j].next)
            if (!taken[(size_t)j]) places_then.push_back(then.shots[(size_t)j].place), at_then.push_back(j);
        // (many copies, a field of one plant: every pair of them would be looked at. They keep the camera's motion)
        if (at_then.empty() || at_now.size() * at_then.size() > 128 * 128) continue;
        if (at_now.size() == 1 && at_then.size() == 1) {   // (what pair_by_place says of one copy and one: within the reach or not)
            double d = 0.0;
            for (int k = 0; k < 3; k++) {
                const double e = (double)places_now[0].place[k] - (double)places_then[0].place[k];
                d += e * e;
            }
            if (std::isfinite(d) && d <= (double)reach * (double)reach) pair(at_now[0], at_then[0]);
            continue;
        }
        const std::vector<int> pairs = dlss_actor::pair_by_place(places_now, places_then, reach);
        for (size_t a = 0; a < pairs.size(); a++)
            if (pairs[a] >= 0) pair(at_now[a], at_then[(size_t)pairs[a]]);
    }
    return out;
}

}   // namespace totk_motion
