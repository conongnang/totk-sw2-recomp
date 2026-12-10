// state_rules (gpu/vk/state_rules.h): the draw-state rules vk_draw.cpp applies to samplers and pipelines (recomp-audit ranks 7,
// 13, 14). No game, no GPU.
#include "../gpu/vk/state_rules.h"

#include <cstdio>

using state_rules::depth_data_nearest;
using state_rules::draws_lines;
using state_rules::line_width;

// (rank 7) A depth image read as data, without a compare, through the game's linear sampler: one texel, as the console reads it
static_assert(depth_data_nearest(true, false, 0, false), "a depth image read as data is sampled nearest");
// (a compare keeps the linear filter: four tests blended, the console's soft shadow edge)
static_assert(!depth_data_nearest(true, true, 0, false), "a depth compare keeps its filter");
// (a min / max reduction's footprint is its point)
static_assert(!depth_data_nearest(true, false, 1, false), "a min reduction keeps its filter");
static_assert(!depth_data_nearest(true, false, 2, false), "a max reduction keeps its filter");
// (colour images keep the game's filter)
static_assert(!depth_data_nearest(false, false, 0, false), "a colour image keeps its filter");
// (RX_VK_DEPTH_DATA_LINEAR=1: the game's filter, for the A/B)
static_assert(!depth_data_nearest(true, false, 0, true), "the switch keeps the game's filter");

// (rank 13) Lines: the line topologies (Vulkan list 1, strip 2, their adjacency forms 6, 7), polygons drawn in NVN's LINE mode
static_assert(draws_lines(1, 2) && draws_lines(2, 2) && draws_lines(6, 2) && draws_lines(7, 2), "line topologies draw lines");
static_assert(draws_lines(3, 1) && draws_lines(4, 1), "triangles in polygon mode LINE draw lines");
static_assert(!draws_lines(3, 2) && !draws_lines(0, 2) && !draws_lines(0, 1), "filled triangles and points draw none");
// (the game's 4.5 on a device with wide lines, within its range; 1 without them, as Vulkan asks)
static_assert(line_width(4.5f, true, 1.0f, 8.0f) == 4.5f, "4.5 drawn 4.5 wide");
static_assert(line_width(2.25f, true, 1.0f, 8.0f) == 2.25f, "2.25 drawn 2.25 wide");
static_assert(line_width(4.5f, false, 1.0f, 8.0f) == 1.0f, "no wide lines: one pixel");
static_assert(line_width(64.0f, true, 1.0f, 8.0f) == 8.0f, "clamped to the device's widest");
static_assert(line_width(0.25f, true, 0.5f, 8.0f) == 0.5f, "clamped to the device's narrowest");
static_assert(line_width(0.0f, true, 1.0f, 8.0f) == 1.0f, "a width of 0 is 1");
static_assert(line_width(-3.0f, true, 1.0f, 8.0f) == 1.0f, "a negative width is 1");

int main() {
    std::printf("state_rules: ok\n");
    return 0;
}
