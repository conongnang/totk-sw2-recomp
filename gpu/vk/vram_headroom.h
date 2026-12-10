// (TotK NS2E) The rules of the memory headroom (gpu/vk/vk_vma.cpp, "the next block ahead of need"): the next VMA block of the
// textures' pools and of each device-local memory type is made on a thread of its own, not on the thread that first needs it.
// The idea is TotK Recomp's runtime/vk_headroom.c (commit d1149e5; MIT, Copyright (c) 2026 Valiantsin Dzerakh); this is written
// anew for Longshot's pools. Header-only, no Vulkan: tests/test_vram_headroom.py compiles and runs it.
#pragma once
#include <cstdint>

namespace vram_headroom {

/// The allocations that wake the headroom thread for their memory type: a block of a pool (the textures' 32 MB ones, VMA's
/// default 32-64 MB ones) or a memory object of an image's own of that size, made on another thread. Smaller ones are
/// buffers and images of their own, which no block ahead would have taken.
inline constexpr uint64_t kWakeBytes = 8ull << 20;

/// How often a memory type seen once is looked at again (ms): a block filled between two looks is made by the thread that
/// needs it, as before.
inline constexpr int kPeriodMs = 500;

/// After an allocation failed anywhere: no spare block kept for this long (ms), and the ones kept go at once.
inline constexpr int kHoldMs = 30000;

/// Whether a spare block of `block` bytes may be kept in a heap the driver counts `usage` of `budget` bytes in: while its use
/// with two blocks more stays under 85% of the budget. The spare block counts against the same budget the textures are held
/// to (vram_compact.h, 85% of the allowance), so near it no headroom is kept and the one kept goes. Unknown budget: none.
inline bool keep(uint64_t usage, uint64_t budget, uint64_t block) {
    return budget && block && usage + 2 * block <= budget / 100 * 85;
}

/// The size the thread asks for to find out whether a pool has room: half its block, the most VMA still puts in a block (more
/// is a memory object of its own). When a block has that much room the allocation lands there and is freed at once; when none
/// has, VMA makes a new block for it, and it stays there as the block's anchor: VMA frees an empty block at the next free in
/// its pool when it keeps another empty one, so a spare block left empty would not last.
inline uint64_t probe_bytes(uint64_t block) { return block / 2; }

/// Whether the headroom is on: RX_VK_HEADROOM unset (on) or as env_on reads it; never on an integrated GPU, whose device-local
/// heap is the PC's RAM (and where no blocks are made at the start either: vram_compact::blocks_at_start).
inline bool on(bool env_says_on, bool integrated) { return env_says_on && !integrated; }

}  // namespace vram_headroom
