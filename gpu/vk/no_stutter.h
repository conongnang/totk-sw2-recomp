// (TotK NS2E, fix/nostutter) What a draw does about a pipeline that is not built yet, and whether the stage libraries
// (VK_EXT_graphics_pipeline_library, RX_VK_GPL) are on: the decisions of vk_draw.cpp's gpl_wanted and draw(), kept apart
// so that a game-free test can check them (tests/test_no_stutter.py).
//
// The stutter a player meets in places no pipeline list covers is pipelines compiled in play. With the stage libraries
// prepared at the setup (prepare_run's warm_libraries: every program's pre-rasterization and fragment libraries, into the
// pipeline cache and the driver's), a draw whose full pipeline is not built links one from them at once (no link-time
// optimisation), and the worker's optimised build replaces it. What is left is a draw whose libraries are cold, or a
// program that is never linked (the mesh fallback): such a draw is left out while a worker builds its pipeline, unless
// leaving it out would lose something no later frame makes again (decide).
#pragma once
#include <cstdint>
#include <cstring>

namespace no_stutter {

/// TotK NS2E's main build id, as MkwVkHost.game_build gives it (lowercase hex)
constexpr const char kTotkBuild[] = "6fc84352f8ff29908d3e708f11be183a9593c8e6";

/// Whether a switch's value says off: "", "0", "false", "off" or "no", any case, spaces around it not counted
/// (longshot_env.h's env_value_off, the one rule for the game's switches)
inline bool value_off(const char* v) {
    static const char* const off[] = {"0", "false", "off", "no"};
    const char* a = v;
    while (*a == ' ' || *a == '\t') a++;
    const char* b = a + std::strlen(a);
    while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r' || b[-1] == '\n')) b--;
    if (a == b) return true;
    for (const char* w : off) {
        size_t k = 0;
        while (a + k < b && w[k] && (a[k] | 0x20) == w[k]) k++;
        if (a + k == b && !w[k]) return true;
    }
    return false;
}

/// Whether the build is TotK's, or not known (null or empty: the setup's preparation runs without the game module, and
/// its stage libraries must be the ones play links from)
inline bool totk_or_unknown(const char* build_id) {
    return !build_id || !*build_id || std::strncmp(build_id, kTotkBuild, sizeof kTotkBuild - 1) == 0;
}

/// A switch that is on by default for TotK (and while the build is not known) and off for any other game: env is the
/// switch's value (null: unset), which decides when set
inline bool totk_default(const char* env, const char* build_id) {
    if (env) return !value_off(env);
    return totk_or_unknown(build_id);
}

/// What draw() does with a draw whose pipeline is not ready and has none to draw with (no linked, cached or quick one yet)
enum class Unready {
    kSkip,    // left out of this frame; a worker builds the pipeline (queued at the draw's first need)
    kQuick,   // one made here without the driver's optimizer (quick_pipeline, must: 10-50 ms on AMD), else waited for
    kWait,    // waited for, the build run here if no worker has begun it (jobs_wait)
};

/// Why a draw might not be left out
struct Draw {
    bool always_wait = false;     // RX_VK_PIPE_SKIP=0: every pipeline waited for
    bool actor_turf = false;      // a mesh draw whose task stage feeds the actor turf pools (its writes are read later)
    bool writes_memory = false;   // a stage stores to global memory, a storage buffer or image: work no later frame repeats
    bool read_back = false;       // a target whose texels have gone to guest memory for the CPU (a pick target, a capture)
    bool one_shot = false;        // a picture taken once, an item's icon (one_shot below; RX_VK_PIPE_ICON)
    bool persistent = false;      // every target holds an earlier frame's picture (what a left-out draw shows instead)
};

/// How long the render thread may link pipelines from the stage libraries in one frame before the rest go to the workers
/// (RX_VK_LINK_BUDGET_MS, unset: kLinkBudgetMs). A link is about 1 ms on AMD's driver, so one or two are not seen, but new
/// scenery brings 20 to 60 materials into one frame: 20-110 ms of links in it. Past the budget a draw that a later frame
/// repeats (decide: kSkip) is left out until a worker has linked its pipeline, a frame or two; any other draw links here as
/// before, whatever was spent
constexpr double kLinkBudgetMs = 3.0;
struct LinkBudget {
    uint64_t frame = ~0ull;
    double used = 0;
    /// whether the frame's next link is a worker's. budget_ms 0 or less: never
    bool spent(uint64_t now, double budget_ms) {
        if (now != frame) frame = now, used = 0;
        return budget_ms > 0 && used >= budget_ms;
    }
    void spend(uint64_t now, double ms) {
        if (now != frame) frame = now, used = 0;
        used += ms;
    }
};

/// The targets of a draw, for one_shot
struct Pass {
    int colors = 0;               // colour targets bound
    bool color_recent = false;    // one of them was rendered into in the frame before
    bool color_new = false;       // one of them was never rendered into before this frame
    bool depth = false;           // a depth target is bound
    bool square_d32 = false;      // the pass is as wide as high, its depth target D32
    bool icon_depth = false;      // an icon-shaped pass (icon_parts) rendered with this depth target earlier in the frame
};

/// Whether a pass has the shape of the one an item's parts are drawn in for its icon: square, D32, two colour targets or more
inline bool icon_parts(int colors, bool square_d32) { return square_d32 && colors >= 2; }

/// Whether a pass is a picture the game takes once, which no later frame draws again: an item's icon (inventory, quick
/// select, Fuse), drawn with the item preview's depth buffer into colour targets that are new, or are an earlier item's.
/// The depth buffer holds an earlier frame's picture, so the draw would pass for one a frame may miss, and the icon the
/// game then keeps lacks a part. A target drawn every frame has a colour target of the frame before; a rotating cube
/// map's faces share a depth buffer too, but have one colour target. After the parts the icon goes on with full-screen passes
/// into one of its colour targets alone, with the same depth target (left out, the icon lacks a part, as a sword's hilt):
/// those are told from a cube map's face by the parts' pass before them in the frame (icon_depth), whose depth target no
/// cube map uses.
/// (From TotK Recomp's runtime/vk_exec.c vk_exec_targets_recent, tfr_note_pass and tfr_icon (MIT, Copyright (c) 2026 Valiantsin
/// Dzerakh; 6d70bcc and 5634209c by Amrsatrio), written after it for this renderer's targets)
inline bool one_shot(const Pass& p) {
    if (!p.depth || !p.colors || p.color_recent) return false;
    return p.color_new || icon_parts(p.colors, p.square_d32) || (p.square_d32 && p.icon_depth);
}

/// Left out only where a later frame draws it again: targets that hold an earlier frame's picture, and no result the game
/// reads later. A draw into a target made this frame is not left out: TotK bakes its terrain's normal tiles into new
/// textures drawn in one frame alone, which the CPU then copies (drawn_writeback.h), and a frame's capture for a menu's
/// background is drawn once; left out, those would stay wrong. read_back_waits: RX_VK_PIPE_READ_BACK (on): a target the
/// CPU reads back (copied into a buffer, or written back into guest memory) gets its pipeline, so the object pick target
/// that Ultrahand and the camera read is not a frame behind; =0 leaves those draws out as before
inline Unready decide(const Draw& d, bool read_back_waits = true) {
    if (d.always_wait) return Unready::kWait;
    if (d.actor_turf || d.writes_memory || d.one_shot || (d.read_back && read_back_waits)) return Unready::kQuick;
    return d.persistent ? Unready::kSkip : Unready::kQuick;
}

}  // namespace no_stutter
