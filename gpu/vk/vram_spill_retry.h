// What is tried for a render target before it goes to the PC's memory because VRAM is full (vk_vma.cpp create_image), after Longshot's
// #4895. A target there is drawn over PCIe every frame it lives; what could make room at once was not asked: images already on their way
// out, pooled targets nothing uses, idle staging arenas behind resizable BAR. Textures are not evicted here, in the middle of a
// recording (Longshot does): the textures give room at the next present (short_of_memory). Targets alone: a small texture given memory
// of its own would use up the driver's count of allocations. Plain rules: tests/test_vram_spill_retry.py
#pragma once

#include <cstdint>

namespace vram_spill_retry {

/// The last of a small card's memory (up to 4.5 GB) is the render targets' alone: a sampled texture that would need new memory there goes
/// to system memory and comes back when there is room (vram_return.h). The sun's shadow map (2048 x 2048, 4 layers, 33 MB) was made when
/// textures had taken the last of 2 GB, and drawn and read over PCIe the GPU's frame took 4 to 5 ms in place of 2.2 (PCIe 5, 16 lanes)
inline constexpr uint64_t kTargetsKeep = 64ull << 20;
/// Whether the card (its largest device-local heap) is one of those: on any other nothing of it is asked when a texture is made
inline bool keeps_last(uint64_t card) { return card && card <= (4608ull << 20); }
inline bool for_targets(uint64_t usage, uint64_t budget, uint64_t bytes, uint64_t card) {
    return keeps_last(card) && budget && usage + bytes + kTargetsKeep > budget;
}

enum class Outcome { failed, dedicated, reaped, pool, staging };

inline const char* outcome_name(Outcome o) {
    switch (o) {
    case Outcome::dedicated: return "memory of its own";
    case Outcome::reaped: return "the images on their way out";
    case Outcome::pool: return "the targets' pool";
    case Outcome::staging: return "the idle staging arenas";
    case Outcome::failed: break;
    }
    return "nothing";
}

/// The steps, each tried once and the next only when the one before gave nothing or not enough. try_alloc(own): a device-local
/// allocation past the driver's budget, with memory of its own or as a share of a block; the others free up to `want` bytes of VRAM
/// at once and return what went (0: nothing, so no try after it)
template <class TryAlloc, class Reap, class DrainPool, class DrainStaging>
Outcome try_device_local(uint64_t want, TryAlloc&& try_alloc, Reap&& reap, DrainPool&& drain_pool, DrainStaging&& drain_staging) {
    if (try_alloc(true)) return Outcome::dedicated;   // (its own size, where a whole block more did not fit)
    const auto after = [&](uint64_t freed) { return freed && (try_alloc(true) || try_alloc(false)); };
    if (after(reap(want))) return Outcome::reaped;
    if (after(drain_pool(want))) return Outcome::pool;
    if (after(drain_staging(want))) return Outcome::staging;
    return Outcome::failed;
}

}  // namespace vram_spill_retry
