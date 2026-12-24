// (TotK NS2E, issue 19) Where TotK's picture is whole and its HUD not yet drawn: the place ReShade's presets take. In Ocarina
// of Time that is the gameplay upscale's output (vk_draw.cpp finish_upscale_picture), a dispatch TotK has not, so a preset
// picked in TotK was never drawn at all.
//
// TotK's own place is its FXAA draw, which also scales the scene to the picture (docs/totk/branch-dynres.md, "The
// scene-to-picture draw"): one full-screen draw a frame, after the bloom and the tone map, into the B10G11R11 picture, on
// every traced frame (host/totk_dynres.c holds the dynamic resolution at 100 %, below which the game copies without it). The
// HUD and the menus draw into the same target after it, and the last draw copies that into the window's sRGB texture: the
// picture is linear light, as ReShade's own targets take it (reshade/fx_runtime.cpp: blits to and from sRGB images).
// Plain code: tests/test_totk_filters.py.
#pragma once

#include <cstdint>

#include "totk_taa.h"   // (is_totk, scene_size)

namespace totk_picture {

/// The program of TotK's FXAA draw, which writes the picture
constexpr uint64_t kPictureDraw = 0x3970ec707e5e4becull;

/// Whether a draw of program key into n colour targets (the first at level and layer, w x h) writes TotK's picture
inline bool picture_draw(uint64_t key, int n, uint32_t level, uint32_t layer, uint32_t w, uint32_t h) {
    return key == kPictureDraw && n == 1 && !level && !layer && totk_taa::scene_size(w, h);
}

} // namespace totk_picture
