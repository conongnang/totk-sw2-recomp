// (TotK NS2E, issue 18) Empty colour slots given a dummy attachment: the rules, kept apart so that a game-free test can check
// them (tests/test_null_attach.py). The method, and what is known of the driver's fault, are TotK Recomp's (runtime/vk_exec.c
// null_attach_view, runtime/vk_caps.c, commits f278e91a, b5b9cc2b and ac694d74, its issue #1971):
//     TotK Recomp: Copyright (c) 2026 Valiantsin Dzerakh (MIT, LICENSE-MIT)
//
// A pass may leave a colour slot below its last bound one empty, and Vulkan lets the pipeline say so with VK_FORMAT_UNDEFINED.
// TotK does: the pass that writes the object-ID picture, which Ultrahand, Fuse, Ascend and Recall read what is aimed at from,
// has nothing at slot 0 and the picture at slot 1. AMD's LLPC compiler (Adrenalin 26.12.1; not 26.11.2) leaves the fragment
// shader's output 1 out of such a pipeline when slot 0's format is undefined and the blend state is dynamic: the picture stays
// blank and none of the four abilities ever finds a target.
//
// So on that compiler an empty slot below the last bound one gets a view of a small-format image that nothing reads, and the
// pipelines name its format, with the slot's writes masked off. It is neither loaded nor stored. A pipeline's key, its saved
// notes and the renderer's own records of a pass keep the slot empty, as the game has it: only what the driver is told changes.
#pragma once
#include <cstdint>

#include <vulkan/vulkan_core.h>

namespace null_attach {

/// The dummy's format: one byte a pixel, and one every device can render to
constexpr VkFormat kFormat = VK_FORMAT_R8_UNORM;
/// The most dummy images made: one serves every pass it covers, so the game takes one or two a render resolution
constexpr int kMax = 24;

/// What the driver is told slot i holds (on: the workaround is on)
constexpr VkFormat format(bool on, VkFormat own) { return on && own == VK_FORMAT_UNDEFINED ? kFormat : own; }

/// The formats of a pipeline's n slots: the game's own array, or, where one of them is empty, `out` with the dummy's there
inline const VkFormat* formats(bool on, const VkFormat* own, int n, VkFormat (&out)[8]) {
    bool any = false;
    for (int i = 0; i < n && i < 8; i++) {
        out[i] = format(on, own[i]);
        any |= out[i] != own[i];
    }
    return any ? out : own;
}

/// The write mask of a slot: none for the dummy's
constexpr uint32_t mask(bool on, VkFormat own, uint32_t written) { return on && own == VK_FORMAT_UNDEFINED ? 0u : written; }

struct Shape {
    uint32_t w = 0, h = 0, samples = 1;
};
/// The smallest of n images that covers a pass of this shape, or -1. (A pass's area may be smaller than its attachments; its
/// samples are theirs)
inline int find(const Shape* have, int n, const Shape& want) {
    int best = -1;
    for (int i = 0; i < n; i++) {
        if (have[i].samples != want.samples || have[i].w < want.w || have[i].h < want.h) continue;
        if (best < 0 || (uint64_t)have[i].w * have[i].h < (uint64_t)have[best].w * have[best].h) best = i;
    }
    return best;
}

}   // namespace null_attach
