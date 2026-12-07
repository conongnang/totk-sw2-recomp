// (TotK NS2E, fix/taa) Temporal anti-aliasing for TotK on Longshot's temporal chain (vk_temporal.cpp): the decisions that
// differ from Ocarina of Time's, kept apart as plain code so a game-free test can check them (tests/test_totk_taa.py).
//
// TotK has no gameplay upscale network for the chain to take the place of: its frame (docs/totk/branch-taa.md, "TotK's
// frame") draws the G-buffer into five targets with a D32F depth, one of them the B10G11R11 light target; the lighting, the
// sky and the transparents then draw into the light target with that depth; the bloom's first pass reads it into a target a
// quarter of its size or less; the tone map, the post passes and the HUD follow; one draw (FXAA, which also scales) copies
// the picture out. So TotK's temporal pass is the chain's "before the bloom" place (pre_bloom.h, temporal_pre_bloom): the
// engine on the light target's linear light after its last draw, its picture written back before the bloom reads it. The
// bloom, tone map, FXAA and HUD then all draw from the anti-aliased scene, and the HUD is never jittered nor run through
// the engine.
//
// What differs from OoT's use of that place:
//  - the scene camera's uniform block is the vertex stage's NVN binding 1 (OoT: 0); its layout is sead's as in OoT (the
//    view-projection at 0x30, the projection at 0x70 with its w row (0, 0, -1, 0) at 0xa0), and the target's size is at
//    0x120 (camera_block);
//  - there is no network to learn the place at, so a frame's passes teach the next at the next frame's first scene draw
//    (vk_temporal.cpp, totk_frame_turn);
//  - the scene is as large as the picture (no upscaling yet): the chain's picture size is the scene's own;
//  - any engine that takes linear light runs there, not DLAA alone (pre_bloom_mode), and the Upscaler row decides it
//    without the "DLAA before the bloom" row, which is OoT's choice between two places TotK does not have;
//  - the skinned-draw actor motion is OoT's vertex layout and is not taken (camera motion only, for now).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "upscaler_rows.h"

namespace totk_taa {

/// TotK NS2E's main build id, as MkwVkHost.game_build gives it (lowercase hex; no_stutter.h kTotkBuild, host/hos_main.c)
constexpr const char kBuild[] = "6fc84352f8ff29908d3e708f11be183a9593c8e6";

/// Whether the game is TotK NS2E (by its build id, never by an address)
inline bool is_totk(const char* build_id) {
    return build_id && std::strncmp(build_id, kBuild, sizeof kBuild - 1) == 0;
}

/// The vertex stage's NVN uniform binding that holds the scene camera's block in TotK's scene draws (OoT: 0)
constexpr int kCameraBinding = 1;

/// The smallest target taken as TotK's scene (its own targets of 1280x720 and below are the bloom's and the half-size passes')
constexpr uint32_t kSceneMinW = 640, kSceneMinH = 360;
inline bool scene_size(uint32_t w, uint32_t h) { return w >= kSceneMinW && h >= kSceneMinH; }

/// Whether a scene draw's viewport (x, y, w, h; all 0: none set, the whole target) covers its whole w x h target. TotK draws
/// a Render resolution under 100 % (and its dynamic resolution's steps) into the top left of its full-size targets, its
/// camera block still naming the targets' size (run taa-fsr67: a 1712x968 scene in 2560x1440 targets): the engine would
/// take the empty rest for picture, so such a frame is not taken
inline bool whole_viewport(const float v[4], uint32_t w, uint32_t h) {
    if (v[2] == 0.0f && v[3] == 0.0f) return true;
    return v[0] == 0.0f && v[1] == 0.0f && v[2] == (float)w && v[3] == (float)h;
}

/// The bytes of a camera block read: the projection at 0x70, the target's size at 0x120
constexpr uint32_t kCameraBytes = 0x130;

/// Whether c (kCameraBytes of a vertex uniform block, as floats) reads as the scene camera of a w x h target: sead's
/// perspective projection at 0x70 (its w row (0, 0, -1, 0) at 0xa0, both focal terms positive, the target's aspect within
/// 2 % of P[1][1] / P[0][0]) and the target's own size at 0x120. The shadow cascades (orthographic: w row (0, 0, 0, 1)), the
/// cube and reflection views (another size) and the inventory's model view (another aspect or size) are not it
inline bool camera_block(const float* c, uint32_t w, uint32_t h) {
    if (!c || !w || !h) return false;
    const float* p = c + 0x70 / 4;
    if (p[12] != 0.0f || p[13] != 0.0f || p[14] != -1.0f || p[15] != 0.0f) return false;
    if (!(p[0] > 0.0f) || !(p[5] > 0.0f) || !std::isfinite(p[0]) || !std::isfinite(p[5])) return false;
    const float aspect = (float)w / (float)h;
    if (std::fabs(p[5] / p[0] - aspect) > 0.02f * aspect) return false;
    return c[0x120 / 4] == (float)w && c[0x124 / 4] == (float)h;
}

/// Whether the Upscaler row's mode as it runs (vk_temporal.h temporal_mode) runs before TotK's bloom: every engine of the
/// chain whose passes take linear light (DLSS, DLAA, FSR 3.1, FSR 4 and its native AA, XeSS and its Native AA, GSR 2). Not
/// the game's own (GAME), Off or MAKO (spatial: nothing temporal to do, and TotK has no network for them to stand in for)
inline bool pre_bloom_mode(int mode) {
    namespace ur = mkwvk::upscaler_rows;
    switch (mode) {
    case ur::DLSS: case ur::DLAA: case ur::FSR3: case ur::FSR4: case ur::FSR4_AA: case ur::XESS: case ur::XESS_AA:
    case ur::SGSR2:
        return true;
    default:
        return false;
    }
}

/// Whether a draw that reads the scene's colour and does not write it (n colour targets, the pass target_w wide) is the bloom's
/// first pass of a scene scene_w wide, where the engine runs (once a frame: ran). Measured at Lookout Landing (frame 3600 of
/// run taa-base, branch-taa.md): after the transparents the light target is read at half size (the refraction's copy, 1280
/// wide), then at a quarter (640x360, the bloom's first pass); the bloom's composite, the tone map, the post passes and the HUD
/// then all draw back into the light target, and the window's copy reads it last
inline bool bloom_start(bool ran, uint32_t scene_w, uint32_t target_w, int n) {
    return !ran && n >= 1 && scene_w && target_w && (uint64_t)target_w * 4 <= scene_w;
}

/// Whether a draw is TotK's scale to the picture (its FXAA, 3970ec707e5e4bec: branch-dynres.md): one colour target, not the
/// scene's own, wider than the scene (scene_w). At a scene as large as the picture it writes in place, and is not this
inline bool scale_draw(int n, bool not_scene, uint32_t scene_w, uint32_t target_w) {
    return n == 1 && not_scene && scene_w && target_w > scene_w;
}

/// Whether a scene of w x h is drawn at the picture's size (pw x ph, the frame's picture as TotK's scale draw or its window
/// crop gives it; 0 when not known yet: the scene's own size is taken). Upscaling from a smaller scene is not done yet: the
/// engine runs only on a scene as large as the picture
inline bool native_scene(uint32_t w, uint32_t h, uint32_t pw, uint32_t ph) {
    if (!w || !h) return false;
    return !pw || !ph || (w == pw && h == ph);
}

// ---- the jitter ----
//
// TotK has no hook site for the camera's jitter (OoT's jitter.view* sites are its own code; TotK Recomp's 1.4.3 site is the
// copy of the projection into each camera block, not found again in the Switch 2 main). The renderer puts it in the camera
// block instead: every copy of the scene camera's block (vertex and fragment stages, NVN binding 1) the GPU reads before the
// engine runs gets this frame's offset in its view-projection (0x30) and projection (0x70) (vk_draw.cpp uniform_range,
// jitter_matrix), as TotK Recomp's site gives it; the game's memory keeps the unjittered camera, which the chain reads and
// gives the same offset (vk_temporal.cpp temporal_note_scene_draw). So the scene's draws and the full-screen passes that rebuild
// positions from the camera (the lighting, the screen-space reflections) agree. RX_VK_TOTK_JITTER=viewport moves the scene
// draws' viewports instead (the first way, kept for comparison): the full-screen passes are then off by the offset times the
// depth's slope, and reflections at a low angle can flicker with the phase (TotK Recomp, docs/agents/symptoms.md).

/// The offset of a phase, in render pixels (x right, y down), in [-0.5, 0.5): the Halton (2, 3) sequence over phases
/// frames, as the chain's other engines take it (dlss_math.h dlss_jitter_pixels)
inline void jitter_pixels(uint64_t frame, int phases, float out[2]) {
    const auto halton = [](int i, int b) {
        float f = 1.0f, r = 0.0f;
        while (i > 0) f /= (float)b, r += f * (float)(i % b), i /= b;
        return r;
    };
    const int n = phases > 0 ? phases : 1;
    const int i = (int)(frame % (uint64_t)n) + 1;
    out[0] = halton(i, 2) - 0.5f;
    out[1] = halton(i, 3) - 0.5f;
}

/// The same offset in clip space as a camera block's projection carries it (what moves the picture's content by it: x right,
/// clip y up), for a scene of w x h
inline void clip_from_pixels(const float px[2], uint32_t w, uint32_t h, float clip[2]) {
    clip[0] = w ? 2.0f * px[0] / (float)w : 0.0f;
    clip[1] = h ? -2.0f * px[1] / (float)h : 0.0f;
}

/// A row-major matrix (a view-projection or a projection) given the clip offset its draws were drawn with: clip x and y gain
/// offset times w (dlss_math.h unjitter's inverse). For sead's projection that is P[0][2] -= x and P[1][2] -= y, where the
/// chain reads the jitter back (vk_temporal.cpp temporal_note_scene_draw: jitter = -P[0][2], -P[1][2])
inline void jitter_matrix(float m[16], const float clip[2]) {
    for (int c = 0; c < 4; c++) {
        m[0 * 4 + c] += clip[0] * m[3 * 4 + c];
        m[1 * 4 + c] += clip[1] * m[3 * 4 + c];
    }
}

/// The viewport (Vulkan's, x right and y down in the target) moved by the offset in pixels, so the content moves by it
inline void jitter_viewport(float& x, float& y, const float px[2]) {
    x += px[0];
    y += px[1];
}

} // namespace totk_taa
