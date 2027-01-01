// The blocks a card of 2 or 3 GB takes its video memory in (after Longshot's #4836, which has the textures' alone; vk_vma.cpp). The driver
// counts a block whole, and every kind of memory keeps one partly empty at the end and the holes of what has gone: in blocks sized for
// cards of 4 to 8 GB that was 240 MB of a full 2 GB card walking through Lookout Landing, while textures in use went to system memory for want
// of room. Halved, it is 130 to 170 MB. Nothing the game draws with is smaller for it. A card of 4 GB and more keeps the sizes it had.
// Header-only, no Vulkan: tests/test_low_vram.py
#pragma once

#include <algorithm>
#include <cstdint>

namespace low_vram {

inline constexpr uint64_t kMB = 1ull << 20;
/// What the card has (its largest device-local heap): a 3 GB card reports 3072 MB or a little less, a 4 GB one 4096 or a little less.
/// 0, not known: not small
inline bool small_card(uint64_t heap) { return heap && heap <= 3584 * kMB; }

/// Each takes the size the other cards have (`rule`) and never gives more.
/// The textures' blocks (image_block)
inline uint64_t texture_block(uint64_t heap, uint64_t rule) { return small_card(heap) ? std::min(rule, 16 * kMB) : rule; }
/// VMA's default blocks (vma_init): the mirrors' memory, the buffers
inline uint64_t default_block(uint64_t heap, uint64_t rule) { return small_card(heap) ? std::min(rule, 16 * kMB) : rule; }
/// The render targets' (target_block_bytes). Targets of every size come and go while a few stay: at 16 MB, 13 blocks (208 MB) held
/// 81 MB of them. A target over 8 MB has memory of its own
inline uint64_t target_block(uint64_t heap, uint64_t rule) { return small_card(heap) ? std::min(rule, 8 * kMB) : rule; }

}  // namespace low_vram
