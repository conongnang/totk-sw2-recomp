// (TotK NS2E) RX_VK_VERIFY_WRITES=1: guest memory the GPU reads, checked for writes nothing reported. Off by default.
//
// Textures and mirrors are brought up to date from guest memory only where a page's write mark was set. A store that sets
// no mark leaves them as they were for as long as the page is not written again: a texture that stays missing, an object
// that is never drawn, and no line in any log. This keeps a hash of each page of the game's pools with the page's write
// generation, and says when the bytes changed while the generation did not and no mark waits to be collected.
//
// What it must not take for a missed write:
//   - a write still on its way: the mark is collected at a submit, and its generation given when the replay takes that
//     submit's capture. A changed page is a suspect first, and a miss only once kSettle ms passed with no generation;
//   - the GPU's own writes: they are stamped when recorded and land later, so a page's hash is only relied on kSettle ms
//     after its generation last moved.
// Pure: no Vulkan, no renderer headers. The caller reads the memory. Test: tests/test_page_verify.py.
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace page_verify {

constexpr uint32_t kSettle = 3000;   // (ms)
constexpr size_t kPage = 4096;

/// A page's (or a whole number of 32-byte groups') hash. Never 0, which stands for "no hash"
inline uint64_t hash(const uint8_t* p, size_t n) {
    constexpr uint64_t k = 0x9E3779B97F4A7C15ull;
    uint64_t h[4] = {k, k ^ 0x55, k ^ 0xAAAA, k ^ 0xFFFFFF};
    size_t i = 0;
    for (; i + 32 <= n; i += 32)
        for (int l = 0; l < 4; l++) {
            uint64_t v;
            std::memcpy(&v, p + i + 8 * l, 8);
            h[l] = (h[l] ^ v) * k, h[l] ^= h[l] >> 29;
        }
    uint64_t r = h[0] ^ (h[1] * 3) ^ (h[2] * 5) ^ (h[3] * 7);
    for (; i < n; i++) r = (r ^ p[i]) * k;
    return (r ^ r >> 32) | 1;
}

enum Result { kNew, kSame, kWritten, kUnsettled, kSuspect, kMissed };

class Pages {
    struct Rec {
        uint64_t hash = 0;       // (0: never seen)
        uint64_t gen = 0;
        uint32_t since = 0;      // (ms: when the generation was first seen as it is)
        uint32_t suspect = 0;    // (ms: when the bytes were first seen changed under it; 0: they are not)
    };
    static constexpr uint64_t kBlock = 1u << 12;
    std::unordered_map<uint64_t, std::unique_ptr<Rec[]>> blocks;

public:
    /// One look at a page: its bytes' hash, its write generation, and whether a write mark waits on it, both read before
    /// and after the bytes (moved: they were not the same). now: ms, not 0
    Result look(uint64_t page, uint64_t h, uint64_t gen, bool marked, bool moved, uint32_t now) {
        auto& b = blocks[page / kBlock];
        if (!b) b.reset(new Rec[kBlock]);
        Rec& r = b[page % kBlock];
        if (!r.hash) {
            r = {h, gen, now, 0};
            return kNew;
        }
        if (marked || moved || gen != r.gen) {   // (written, and the tracking knows)
            r = {h, gen, now, 0};
            return kWritten;
        }
        if (h == r.hash) {   // (or changed and put back while a write of the same bytes was on its way)
            r.suspect = 0;
            return kSame;
        }
        if (now - r.since < kSettle) {
            r.hash = h;
            return kUnsettled;
        }
        if (!r.suspect) {
            r.suspect = now;
            return kSuspect;
        }
        if (now - r.suspect < kSettle) return kSuspect;
        r = {h, gen, now, 0};   // (told once: from here on as it is now)
        return kMissed;
    }
};

}  // namespace page_verify
