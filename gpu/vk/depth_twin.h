// Depth twins: a colour image sampled through a depth-compare ("shadow") sampler (vk_texture.cpp texture_depth_twin_sync,
// vk_draw.cpp build_descriptors).
//
// NVN, like Maxwell and Ampere, compares any single-channel float or unorm texel against the reference: TotK samples its
// shadow data, an R32_SFLOAT texture, with a compare sampler. Vulkan compares only formats with
// VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_DEPTH_COMPARISON_BIT, which AMD's drivers give depth formats alone; the renderer then
// bound nothing there (the shader read a null descriptor) and every shadow lookup came back lit. Such an image gets a depth
// twin of the same size and bits, R32_SFLOAT as D32_SFLOAT and R16_UNORM as D16_UNORM (the bit patterns mean the same
// value in both), copied from the colour image whenever the GPU or an upload wrote it since the last copy, and the compare
// sampler reads the twin. Design: TotK Recomp's runtime/vk_exec_draw.c depth twins (MIT), after Savage Wind Recomp's.
// Plain integers (the Vulkan enum values), so the rule is tested without Vulkan's headers.
#pragma once

#include <cstdint>

namespace depth_twin {

constexpr uint32_t kR16Unorm = 70;     // VK_FORMAT_R16_UNORM
constexpr uint32_t kR32Sfloat = 100;   // VK_FORMAT_R32_SFLOAT
constexpr uint32_t kD16Unorm = 124;    // VK_FORMAT_D16_UNORM
constexpr uint32_t kD32Sfloat = 126;   // VK_FORMAT_D32_SFLOAT
constexpr uint32_t kUndefined = 0;

/// The depth format of the same bits a colour view format is compared as, or kUndefined where there is none
constexpr uint32_t format_for(uint32_t colour) {
    return colour == kR32Sfloat ? kD32Sfloat : colour == kR16Unorm ? kD16Unorm : kUndefined;
}

/// A binding samples a twin: its sampler compares, the device cannot compare its view format, and there is a twin format
constexpr bool wanted(uint32_t view_format, bool comparison, bool device_compares) {
    return comparison && !device_compares && format_for(view_format) != kUndefined;
}

/// The twin is copied again: never copied yet, or the colour image was written (its write count moved) since
constexpr bool stale(bool copied, uint64_t copied_seq, uint64_t write_seq) {
    return !copied || copied_seq != write_seq;
}

}  // namespace depth_twin
