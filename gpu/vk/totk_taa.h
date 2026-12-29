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
#include <vector>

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

/// Whether a depth target of a VkFormat may be the scene's own. The scene's is D32F; the deferred lighting draws into the light
/// target, with the scene camera's block and at the scene's size, over a D16 depth of its own (branch-taa2.md, "TotK's frame
/// after the G-buffer"). Where no depth-only draw into the light target comes first in the frame (Hyrule Field, Kakariko:
/// issue 20), the lighting's was the first single-target draw with a camera, and the engine was given its depth: the history
/// was rejected (the picture shook by the jitter), the motion was another depth's (a ghost of the picture in a walk), and
/// the effects point never came
constexpr int kLightingDepth = 124;   // (VK_FORMAT_D16_UNORM)
inline bool scene_depth_format(int format) { return format != kLightingDepth; }

/// The scene's light target among a draw's n colour targets: one of the two a frame before was told by (known), or null. The
/// G-buffer's draws write it beside others of its format, so only a target already known to be the scene's is taken
template <class T> inline T* scene_among(T* const* colors, int n, const T* known0, const T* known1) {
    for (int i = 0; i < n; i++)
        if (colors[i] && (colors[i] == known0 || colors[i] == known1)) return colors[i];
    return nullptr;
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

// ---- the effects point (fix/taa2) ----
//
// At the bloom's start the light target also holds what the game draws over the lit scene: the fog and cloud layers, the
// transparents and the particles. They have no motion of their own and the engine took them with the motion of the surface
// behind: dust and sparks smeared or vanished (TotK Recomp, docs/agents/symptoms.md; its runtime/vk_dlaa.c effects_point,
// commits 40c0071 and 7bd579d). So the engine runs earlier, on the solid lit scene with the fog and cloud composites in it,
// and the particles are drawn over its picture without jitter, as the game draws them without an engine.
//
// The Switch 2 frame (docs/totk/branch-taa2.md, "TotK's frame after the G-buffer", run taa2-trace at Lookout Landing):
// after the G-buffer and the decals (6 and 8 targets with the scene depth, the light target among them), the deferred
// lighting draws into the light target alone with a depth of its own (2e0a30a50e6f8447..ba57878e05b59317, 12 draws, clearing
// it); then the sky and fog with the scene depth (df43944113cd86f1); a half-size layer (clouds and fog, RGBA16F) composited
// back by one full-screen draw without depth (c5b47348a747cb7a); a half-size copy of the light target (90306011afccad39, a
// reader); then the transparents and particles with the scene depth (64d2638b9957bc92.., 7 draws); then the bloom. The
// effects point is the first single-target draw into the scene with the scene depth after a single-target draw into it
// without depth (the composite, TotK Recomp's FX_COMPOSITE: the layers decide per pixel from the scene depth whether a pixel
// is sky, and run after the engine they left bright dots along ridges that flickered with the jitter). Point::Lighting takes
// the first single-target draw with the scene depth after the lighting's (a single-target draw with another depth) instead:
// 40c0071 without the composite wait, for comparison.
//
// TotK Recomp's safety net is kept: a frame's passes change with what is on screen, and an engine that ran before the
// particles in one frame and after them in the next would make the picture flicker. The early point is taken only once it
// has held kSteady frames in a row (seen, and no G-buffer pass drawn into the scene after it); a frame it does not fit runs
// the engine at the bloom's start and starts the count again.

/// Where the engine runs in TotK's frame (RX_VK_TOTK_TAA_POINT: bloom, effects (the default), lighting)
enum class Point { Bloom = 0, Effects = 1, Lighting = 2 };

/// RX_VK_TOTK_TAA_POINT's value as a Point (unset or unknown: Effects)
inline Point point_from(const char* v) {
    if (!v || !*v) return Point::Effects;
    if (!std::strcmp(v, "bloom") || !std::strcmp(v, "0")) return Point::Bloom;
    if (!std::strcmp(v, "lighting") || !std::strcmp(v, "2")) return Point::Lighting;
    return Point::Effects;
}

/// Frames in a row the early point must hold before the engine runs there (TotK Recomp's FX_STEADY)
constexpr uint32_t kSteady = 60;

/// A draw's depth target, as the effects point tells them: none, the scene's (the scene camera's), another one
enum class Depth { None = 0, Scene = 1, Other = 2 };

/// One frame's draws into the scene's light target, in stream order, from the frame's first scene camera on
struct EffectsPoint {
    uint64_t frame = 0;
    bool started = false;     // (a draw into the scene this frame)
    bool lit = false;         // (a single-target draw into the scene with another depth than the scene's: the lighting)
    bool composite = false;   // (a single-target draw into the scene without a depth since the last multi-target one)
    bool waiting = false;     // (the point's condition holds (the composite, or the lighting, came) and no draw came yet)
    bool seen = false;        // (the point came this frame)
    bool broken = false;      // (a multi-target pass drew into the scene after it)
    uint32_t steady = 0;      // (frames in a row, before this one, in which the point came and held)
    uint64_t missed = 0, broke = 0, empty = 0;   // (frames with a scene in which the point's condition never held / the point
                                                 // came and broke / the condition held and nothing was drawn after it: the
                                                 // status line)
};

/// The frame turn: the frame before counted (its point came and held: one more; else none), this frame begun
inline void effects_frame(EffectsPoint& e, uint64_t frame) {
    if (e.frame == frame) return;
    // (a frame whose composite came with nothing of the scene drawn after it, no particles in view, held too: its engine ran
    // at the bloom's start, on the same picture the point would have given it)
    const bool held = e.started && (e.seen || e.waiting) && !e.broken && frame == e.frame + 1;
    if (e.started && !e.seen && !e.waiting) e.missed++;
    if (e.started && !e.seen && e.waiting) e.empty++;
    if (e.started && e.seen && e.broken) e.broke++;
    e.steady = held ? (e.steady < 0xffffffu ? e.steady + 1 : e.steady) : 0;
    e.frame = frame, e.started = e.lit = e.composite = e.waiting = e.seen = e.broken = false;
}

/// A draw into the scene's light target (n colour targets, one of them the scene's; its depth target): whether the engine
/// runs before it (the point, it has held kSteady frames, and the mode is not Bloom). The point is noted (seen) whatever the
/// mode and whether or not the engine runs there
inline bool effects_draw(EffectsPoint& e, Point mode, uint64_t frame, int n, Depth depth) {
    effects_frame(e, frame);
    e.started = true;
    if (n != 1) {   // (a G-buffer or decal pass: before the point, the scene still being drawn; after it, the point broke)
        if (e.seen) e.broken = true;
        e.lit = e.composite = e.waiting = false;
        return false;
    }
    if (e.seen) return false;
    if (depth == Depth::Other) e.lit = true;
    if (depth == Depth::None) e.composite = true;
    e.waiting = mode == Point::Lighting ? e.lit : e.composite;
    if (depth != Depth::Scene || !e.waiting) return false;
    e.seen = true, e.waiting = false;   // (=bloom too: the reactive mask is taken from here, temporal_totk_reactive_copy)
    return mode != Point::Bloom && e.steady >= kSteady;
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

/// A camera block's first n bytes given the frame's jitter (the view-projection at 0x30 and the projection at 0x70, where n holds
/// them) and written to `to`, once and in order. `to` is only written: it is the card's own memory, where each word the CPU reads
/// is a trip over PCIe (the matrices changed in place there took 0.8 ms of a frame, for 31 copies)
inline void jittered_copy(uint8_t* to, const uint8_t* block, uint64_t n, const float clip[2]) {
    uint8_t head[0xb0];
    const uint64_t h = n < sizeof head ? n : sizeof head;
    std::memcpy(head, block, h);
    for (const uint32_t at : {0x30u, 0x70u}) {
        if (h < at + 64) continue;
        float m[16];
        std::memcpy(m, head + at, sizeof m);
        jitter_matrix(m, clip);
        std::memcpy(head + at, m, sizeof m);
    }
    std::memcpy(to, head, h);
    if (n > h) std::memcpy(to + h, block + h, n - h);
}

/// A recording's jittered copy of a camera block (vk_draw.cpp uniform_range), for every draw that reads it. The scene's draws,
/// thousands a frame, each ask for it, at the vertex and the fragment stage: whether it stands is told from what a block's
/// contents can change with, without reading the block (read and hashed for each: 2.4 ms of a frame at FSR 3.1)
struct CamCopy {
    uint64_t addr = 0, n = 0, at = 0;     // (the block's first n bytes, at this place of the recording's stream)
    uint64_t updates = 0, view = 0;       // (the stream's uniform updates and the captures it was last read under:
                                          //  vk_internal.h ub_generation, memory_capture_view)
    std::vector<uint8_t> bytes;           // (as read, without the jitter)
    float clip[2]{};
    bool on = false;

    bool of(uint64_t a, uint64_t want, const float c[2]) const {
        return on && addr == a && n >= want && clip[0] == c[0] && clip[1] == c[1];
    }
    /// The copy serves a draw that reads want bytes of the block at a: nothing it was read from has changed
    bool stands(uint64_t a, uint64_t want, const float c[2], uint64_t now_updates, uint64_t now_view) const {
        return of(a, want, c) && updates == now_updates && view == now_view;
    }
    /// Something changed (another block's update, most often): the block's n bytes now are the copy's still, so it stands
    bool same(const uint8_t* now) const { return !std::memcmp(bytes.data(), now, n); }
};

/// The viewport (Vulkan's, x right and y down in the target) moved by the offset in pixels, so the content moves by it
inline void jitter_viewport(float& x, float& y, const float px[2]) {
    x += px[0];
    y += px[1];
}

} // namespace totk_taa
