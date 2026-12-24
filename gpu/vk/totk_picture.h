// (TotK NS2E, issue 19) Where TotK's picture is whole and its HUD not yet drawn: the place ReShade's presets take. In Ocarina
// of Time that is the gameplay upscale's output (vk_draw.cpp finish_upscale_picture), a dispatch TotK has not, so a preset
// picked in TotK was never drawn at all.
//
// TotK's own place is its FXAA draw, which also scales the scene to the picture (docs/totk/branch-dynres.md, "The
// scene-to-picture draw"): one full-screen draw, after the bloom and the tone map, into the B10G11R11 picture. The HUD and
// the menus draw into the same target after it, and the last draw copies that into the window's sRGB texture: the picture is
// linear light, as ReShade's own targets take it (reshade/fx_runtime.cpp: blits to and from sRGB images).
//
// The game leaves FXAA out of some frames, whole scenes long: at a field of view of 120 it never drew it at Lookout Landing,
// and at the usual one not before some 800 frames after the load. The picture is then the target of the draw before it, the
// bloom's composite, and the HUD goes on that. Which frame it is shows only at the next draw that touches the picture, so the
// composite's target waits for the preset (Waiting): FXAA takes the wait's place, and any other draw into the picture or from
// it (the HUD's first, or the window's copy with the HUD hidden) has the preset recorded before it.
// Plain code: tests/test_totk_filters.py.
#pragma once

#include <cstdint>

#include "totk_taa.h"   // (is_totk, scene_size)

namespace totk_picture {

/// The program of TotK's FXAA draw, which writes the picture
constexpr uint64_t kPictureDraw = 0x3970ec707e5e4becull;
/// The bloom's composite and tone map, which writes the picture where the game leaves FXAA out
constexpr uint64_t kCompositeDraw = 0xb54d1315c967e5caull;
/// The copy of the composite's picture that FXAA reads, drawn with it and only then
constexpr uint64_t kPictureCopy = 0xab5a27abbe1ac6a4ull;

/// Whether a draw of program key into n colour targets (the first at level and layer, w x h) writes TotK's picture
inline bool picture_draw(uint64_t key, int n, uint32_t level, uint32_t layer, uint32_t w, uint32_t h) {
    return key == kPictureDraw && n == 1 && !level && !layer && totk_taa::scene_size(w, h);
}
/// The same for the bloom's composite
inline bool composite_draw(uint64_t key, int n, uint32_t level, uint32_t layer, uint32_t w, uint32_t h) {
    return key == kCompositeDraw && n == 1 && !level && !layer && totk_taa::scene_size(w, h);
}

/// The composite's picture, until the preset is on it or FXAA has made the frame's picture from it
struct Waiting {
    const void* picture = nullptr;
    uint64_t frame = 0;
    uint64_t done = UINT64_MAX;   // (the last frame whose preset was recorded before a draw: an FXAA after it records none)

    /// The composite drew into target
    void composite(const void* target, uint64_t now) { picture = target, frame = now; }

    /// FXAA drew: whether the preset goes on its picture
    bool fxaa(uint64_t now) {
        picture = nullptr;
        return done != now;
    }

    /// Whether the preset goes on the waiting picture before a draw of program key (touches: it draws into the picture or
    /// samples it)
    bool before(uint64_t key, bool touches, uint64_t now) {
        if (!picture) return false;
        if (frame != now) return picture = nullptr, false;   // (a frame that showed no such picture)
        if (!touches || key == kPictureCopy || key == kPictureDraw) return false;
        picture = nullptr, done = now;
        return true;
    }
};

} // namespace totk_picture
