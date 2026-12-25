// (TotK NS2E) RX_VK_VERIFY_MIRRORS=1: the VRAM copies of the game's memory compared with that memory. Off by default.
//
// Vertices, indices, constants and storage buffers are read from VRAM copies (mirrors) of the game's pools, brought up to
// date by the pages known to be written. A page the tracking was not told of stays as it was in the copy, and the GPU draws
// from old bytes: a mesh that is not seen, with every draw made and no line in the log. RX_VK_VERIFY_WRITES cannot see it: it
// takes a page as it first finds it in a pool as right.
//
// This judges looks at a page both sides claim to agree on: the copy's bytes, the memory's, the page's write generation. What
// it must not take for a fault is a write on its way (the mark is collected at a submit and its generation given later), so
// a page that differs is a suspect, and stale only once it is found again kSettle ms later with the same generation and the
// same bytes on both sides. Told once; and when a told page agrees again, that is told too.
// Pure: no Vulkan, no renderer headers. Test: tests/test_mirror_audit.py.
#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace mirror_audit {

constexpr uint32_t kSettle = 3000;   // (ms)
constexpr size_t kSuspects = 1u << 16;

enum Result { kSame, kMoved, kSuspect, kStale, kTold, kHealed, kResults };

class Judge {
    struct Suspect {
        uint64_t gen, memory, copy;   // (the page's generation, and the hashes of the two sides)
        uint32_t since, looked;       // (ms)
        bool told;
    };
    std::unordered_map<uint64_t, Suspect> suspects;

public:
    /// One look at a page. moved: its generation or its mark changed between the copy's read and the memory's. now: ms
    Result look(uint64_t page, uint64_t gen, uint64_t memory, uint64_t copy, bool moved, uint32_t now) {
        const auto it = suspects.find(page);
        if (moved || memory == copy) {
            const bool told = it != suspects.end() && it->second.told;
            if (it != suspects.end()) suspects.erase(it);
            return told ? kHealed : moved ? kMoved : kSame;
        }
        if (it == suspects.end()) {
            if (suspects.size() < kSuspects) suspects.emplace(page, Suspect{gen, memory, copy, now, now, false});
            return kSuspect;
        }
        Suspect& s = it->second;
        s.looked = now;
        if (s.told) return kTold;
        if (s.gen != gen || s.memory != memory || s.copy != copy) {   // (written meanwhile: from the start again)
            s = {gen, memory, copy, now, now, false};
            return kSuspect;
        }
        if (now - s.since < kSettle) return kSuspect;
        s.told = true;
        return kStale;
    }
    /// The suspects not yet told that wait for their second look, at most n: looked at again now
    void due(uint32_t now, size_t n, std::vector<uint64_t>& out) {
        for (auto& [page, s] : suspects) {
            if (out.size() >= n) return;
            if (s.told || now - s.looked < kSettle) continue;
            s.looked = now;   // (asked for once, whether or not the look comes about)
            out.push_back(page);
        }
    }
    size_t stale() const {
        size_t n = 0;
        for (const auto& [page, s] : suspects) n += s.told;
        return n;
    }
};

}  // namespace mirror_audit
