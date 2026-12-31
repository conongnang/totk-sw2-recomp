// (TotK NS2E, issue #37) A small texture the GPU drew, written back into guest memory, on a 4 KB page it shares with other
// things (vk_texture.cpp flush_finish). tests/test_shared_page_writeback.py
//
// A write-back leaves out what the CPU wrote since the drawing, which it knows by the page. A texture smaller than a page
// shares its page: a CPU write beside it marks the page, and all of the texture's texels were left out. TotK's object pick reads
// three 4x4 targets back (the object, its box on the screen, its depth) from two sets in turn; one set's box and depth lie
// 0x40 bytes after a buffer the CPU writes every frame, so every other box was zero and the Purah Pad's camera, which wants the
// box to fill a part of its frame, never named its subject.
//
// So for a texture this small the bytes tell: its memory is copied as each drawing is recorded, and what still holds that copy
// at the write-back was not written by the CPU.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace shared_page {

constexpr uint64_t kPage = 4096;
/// A texture at most a page large that does not have its pages to itself, in a pool's own memory (not a virtual pool's)
constexpr bool watched(uint64_t gpu, uint64_t size) {
    return size && size <= kPage && gpu < (1ull << 40) && ((gpu | size) & (kPage - 1));
}

using Runs = std::vector<std::pair<uint64_t, uint64_t>>;

/// runs: the parts of a texture (offsets, in order) whose pages the CPU wrote since the drawing. Narrowed to the 4-byte words
/// that are no longer as they were at the drawing (was, now: the texture's n bytes then and now). Returns the bytes taken out
inline uint64_t narrow(Runs& runs, const uint8_t* was, const uint8_t* now, uint64_t n) {
    Runs out;
    uint64_t freed = 0;
    for (const auto& [a, b] : runs) {
        const uint64_t end = std::min(b, n);
        for (uint64_t at = a; at < end;) {
            const uint64_t next = std::min(end, (at & ~uint64_t{3}) + 4);
            if (std::memcmp(was + at, now + at, (size_t)(next - at)) == 0) freed += next - at;
            else if (!out.empty() && out.back().second == at) out.back().second = next;
            else out.push_back({at, next});
            at = next;
        }
        if (b > std::max(a, n)) out.push_back({std::max(a, n), b});   // (past the copy: not known, the CPU's)
    }
    runs.swap(out);
    return freed;
}

} // namespace shared_page
