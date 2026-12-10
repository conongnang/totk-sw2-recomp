// Small rules of the draw state that vk_draw.cpp applies where it makes samplers and pipelines (recomp-audit ranks 7, 13,
// 14): kept here, without Vulkan's or the renderer's types, so tests/state_rules_test.cpp checks them with no game and no GPU.
#pragma once

#include <cstdint>

namespace state_rules {

/// (rank 7, TotK Recomp 6029719 after MacNativeGames 6283599) Whether a texture's sampler is made nearest (mag, min and between
/// levels, no anisotropy) whatever the game's filter: a depth (or stencil) image the shader reads as data, without a compare.
/// The console reads one texel there; filtered, a pixel at an object's edge gets a depth between the object's and what is
/// behind it. Not with a min / max reduction (reduction: NVN's, 0 none), whose footprint is the point, and not when off
/// (RX_VK_DEPTH_DATA_LINEAR=1). A compare keeps its linear filter (percentage-closer filtering, vk_draw.cpp sampler_make)
constexpr bool depth_data_nearest(bool depth_image, bool compare, uint8_t reduction, bool off) {
    return depth_image && !compare && !reduction && !off;
}

/// (rank 13) Whether a draw rasterizes lines: a line topology (Vulkan's 1, 2, 6, 7: list, strip and their adjacency forms) or
/// NVN's polygon mode LINE (1) for its polygons
constexpr bool draws_lines(int vk_topology, unsigned nvn_polygon_mode) {
    const bool line_topology = vk_topology == 1 || vk_topology == 2 || vk_topology == 6 || vk_topology == 7;
    const bool point_topology = vk_topology == 0;
    return line_topology || (nvn_polygon_mode == 1 && !point_topology);
}

/// (rank 13, M058) The width a line draw is made with: the game's (SetLineWidth) within the device's range where it has wide
/// lines (Vulkan's wideLines), else 1, the only width Vulkan allows without them. A width that is not a number or not above 0
/// is 1
constexpr float line_width(float game, bool wide_lines, float lo, float hi) {
    if (!wide_lines || !(game > 0.0f)) return 1.0f;
    return game < lo ? lo : game > hi ? hi : game;
}

}  // namespace state_rules
