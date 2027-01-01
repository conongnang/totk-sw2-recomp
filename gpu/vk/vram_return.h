// Textures that went to system memory while VRAM was full (vk_vma.cpp create_image, its last resort) come back once there is room
// (vk_texture.cpp textures_return). They stayed there for as long as the game kept them: after the walk through Lookout Landing on a
// 2 GB card 175 MB of textures in use were read over PCIe in every frame, with room in the blocks beside them. Plain rules:
// tests/test_vram_return.py
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vram_return {

/// What one look (every 10 presents) brings back at most: a copy on the GPU each, at the speed of PCIe
inline constexpr uint64_t kLookBytes = 32ull << 20;
inline constexpr size_t kLookTextures = 16;
/// Only what the last presents used: an older one is the eviction's
inline constexpr uint64_t kUsedWithin = 30;
/// After a look that found no room for the first one, none for this many presents
inline constexpr uint64_t kRest = 60;

/// What the driver's count may still grow by: up to 95% of what it allows, short of the 97% where the textures are squeezed
inline uint64_t room(uint64_t used, uint64_t allowed) {
    const uint64_t line = allowed / 100 * 95;
    return line > used ? line - used : 0;
}
/// A render target of this size in system memory and no room for it: a sampled texture gives it its own (TotK's sun shadow map, 33 MB,
/// drawn and read over PCIe took the GPU's frame from 2.6 to 4.5 ms on 16 lanes of PCIe 5; a texture is read in part, and only read)
inline constexpr uint64_t kSwapFrom = 4ull << 20;

/// With no room for a new block only free space of the blocks that are there, which does not raise the count: of no use to a texture
/// larger than this
inline constexpr uint64_t kInBlocks = 8ull << 20;

struct Candidate {
    uint64_t unused;   // (presents since its last use)
    uint64_t bytes;
    size_t index;      // (the caller's)
};
/// Which of the sampled textures with memory of their own, which goes back to the driver whole, makes `need` bytes of room: one out of use
/// before one in use, then the smallest that does. SIZE_MAX: none
inline size_t holder(const std::vector<Candidate>& c, uint64_t need) {
    const Candidate* best = nullptr;
    const auto idle = [](const Candidate& x) { return x.unused > kUsedWithin; };
    for (const Candidate& x : c) {
        if (x.bytes < need) continue;
        if (!best || idle(x) != idle(*best) ? !best || idle(x) : x.bytes < best->bytes) best = &x;
    }
    return best ? best->index : SIZE_MAX;
}

/// The order they are tried in, and how many: of those that may fit (`room`, above) the larger first (each saves that much PCIe
/// traffic a frame), up to the look's bounds; at least one, however large
inline void choose(std::vector<Candidate>& c, uint64_t room) {
    const uint64_t most = std::max(room, kInBlocks);
    std::erase_if(c, [&](const Candidate& x) { return x.unused > kUsedWithin || x.bytes > most; });
    std::sort(c.begin(), c.end(), [](const Candidate& a, const Candidate& b) { return a.bytes != b.bytes ? a.bytes > b.bytes : a.index < b.index; });
    uint64_t sum = 0;
    size_t n = 0;
    while (n < c.size() && n < kLookTextures && (!n || sum + c[n].bytes <= kLookBytes)) sum += c[n++].bytes;
    c.resize(n);
}

}  // namespace vram_return
