// (TotK NS2E, issue 18) Which guest work was left out because its pipeline was still compiling, and whether it ran later: the
// bookkeeping of vk_draw.cpp's lines, kept apart so that a game-free test can check it (tests/test_left_out.py).
//
// A draw or dispatch left out is made good by the same work in a later frame, or lost. The log said neither: dispatches had 40
// debug lines in all, which a movie's upscale networks used up in one second, and draws had none. Here each piece of work (a
// dispatch's program, a draw's pipeline) is told of once when it is first left out and once when it runs, and the ones that
// never ran are named in the census.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

namespace left_out {

enum class Kind : uint8_t {
    kDispatch,      // a compute program's dispatch
    kNetwork,       // one of an upscale network's (cooperative matrix): repeated every frame it runs, and many at once
    kDraw,          // a draw into a target drawn in the frame before too
    kDrawOld,       // a draw into targets last drawn longer ago: a picture made once would stay without it
    kMeshFallback,  // a mesh fallback's draw
};
constexpr int kKinds = 5;
/// The pieces of work of each kind that get their own lines. Each kind has its own, so that none uses up another's; a draw into
/// a target drawn every frame is only counted
constexpr int kLines[kKinds] = {64, 4, 0, 64, 8};

inline const char* name(Kind k) {
    static const char* const n[kKinds] = {"dispatch", "network dispatch", "draw", "draw into older targets", "mesh fallback draw"};
    return n[(int)k];
}

struct Entry {
    uint64_t key = 0;      // (the program's, for the log)
    uint64_t first = 0;    // the frame it was first left out in
    uint64_t last = 0;     // the last one
    uint64_t times = 0;    // how often, until it ran
    Kind kind = Kind::kDispatch;
    bool said = false;     // it has its own lines
};

class Tally {
public:
    /// Work `id` of program `key` was left out in `frame`. True: the first time, and it has a line
    bool left(uint64_t id, uint64_t key, Kind kind, uint64_t frame) {
        std::lock_guard lk(mu_);
        times_[(int)kind]++;
        auto [it, fresh] = pending_.try_emplace(id);
        Entry& e = it->second;
        if (fresh) {
            e.key = key, e.first = frame, e.kind = kind;
            e.said = said_[(int)kind] < kLines[(int)kind];
            said_[(int)kind] += e.said;
            works_[(int)kind]++;
            slots_[slot(id)].fetch_add(1, std::memory_order_relaxed);
        }
        e.last = frame, e.times++;
        return fresh && e.said;
    }

    /// Whether `ran` may have something to say of `id`: one relaxed load, for every draw and dispatch
    bool waiting(uint64_t id) const { return slots_[slot(id)].load(std::memory_order_relaxed) != 0; }

    /// Work `id` is recorded now. True: it had been left out and has a line, `out` what is known of it
    bool ran(uint64_t id, Entry& out) {
        if (!waiting(id)) return false;
        std::lock_guard lk(mu_);
        const auto it = pending_.find(id);
        if (it == pending_.end()) return false;
        out = it->second;
        pending_.erase(it);
        slots_[slot(id)].fetch_sub(1, std::memory_order_relaxed);
        ran_[(int)out.kind]++;
        return out.said;
    }

    /// The session so far, "" when nothing was left out: each kind's works, how often, how many ran later; then the works
    /// that have not run since, the kinds a later frame may not repeat first, at most `most` of them
    std::string summary(int most = 24) {
        std::lock_guard lk(mu_);
        std::string s;
        for (int k = 0; k < kKinds; k++) {
            if (!times_[k]) continue;
            s += (s.empty() ? "" : "; ") + std::string(name((Kind)k)) + ": " + std::to_string(works_[k]) + " left out " +
                 std::to_string(times_[k]) + " times, " + std::to_string(ran_[k]) + " ran later";
        }
        if (s.empty() || pending_.empty()) return s;
        s += "; not run since:";
        int n = 0;
        for (const Kind k : {Kind::kDispatch, Kind::kDrawOld, Kind::kMeshFallback, Kind::kDraw, Kind::kNetwork})
            for (const auto& [id, e] : pending_) {
                if (e.kind != k || n >= most) continue;
                char key[24];
                static const char hex[] = "0123456789abcdef";
                for (int i = 0; i < 16; i++) key[i] = hex[(e.key >> (60 - 4 * i)) & 15];
                key[16] = 0;
                s += std::string(n++ ? ", " : " ") + key + " (" + name(k) + ", frames " + std::to_string(e.first) + " to " +
                     std::to_string(e.last) + ")";
            }
        if (pending_.size() > (size_t)n) s += " and " + std::to_string(pending_.size() - (size_t)n) + " more";
        return s;
    }

private:
    static size_t slot(uint64_t id) { return (size_t)((id * 0x9E3779B97F4A7C15ull) >> 54); }
    std::mutex mu_;
    std::unordered_map<uint64_t, Entry> pending_;
    std::atomic<uint32_t> slots_[1024]{};   // (how many of pending_ fall in each)
    uint64_t times_[kKinds]{}, works_[kKinds]{}, ran_[kKinds]{};
    int said_[kKinds]{};
};

}  // namespace left_out
