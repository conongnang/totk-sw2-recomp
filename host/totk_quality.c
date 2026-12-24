/* (totk) TotK's sun shadow map size and cascade range, its grass range, and its thunderstorm lightning above 60 fps
   (fix/shadowq): TotK Recomp's quality sets shadow, cascade and grass and its set lightning, found again in the Switch 2
   main (recomp/patches-v143.txt and runtime/resolution.c shadow_init, res_shadow_range and res_grass_range; MIT,
   Copyright (c) 2026 Valiantsin Dzerakh).

   - **Shadow map size** (site totk.shadowSize, `before` the `add w14, w14, #7` of the sun shadow controller
     f_80948d88, Switch 1 1.4.3 main+0x683604): each frame the controller sizes the sun's cascades (a D16 2D array of
     four layers) between a tier's least and largest size (u16 pairs in a table, +0x78 of its owner) by how much of the
     view they cover, then rounds it up to a multiple of 8; every new size is a new texture from the dynamic texture
     heap, and the shadow texels move with each change, so thin shadows crawl and leaf shadows look blocky up close.
     With a fixed size the callback writes it in w14: one texture, steady texels, sharper above the game's. The heap
     grows by what the larger maps take (hos_totk_shadow_heap_kib, host/totk_heap.c).
   - **Cascade range** (value totk.cascadeScale, sites totk.cascadeNear and totk.cascadeFar, 1.4.3 main+0x6836ec and
     main+0x683740): the same controller writes the cascade boundaries d[1..n] each frame (d = [cascade set + 0x308]);
     the rules scale each by shadow range / 100 where it is loaded for its store. d[0], the first cascade's start,
     stays. TotK Recomp's four constructor sites (20, 40, 80, 160 m at 0x8082e25c..) are left out: in the field the
     controller's own boundaries win (its issue #606), and they do here too.
   - **Grass range** (values totk.grassScale, totk.grassMapPx, totk.grassCutPx; the grass map's constructor f_80ab9478
     and f_8211d960, 1.4.3 main+0xa38e58 and main+0x2063454): the near grass map, from which blades grow, covers 62.5 m
     around the camera (3.90625 m a step, 31.25 m in its half mode) in a 256 x 256 map and a 128 x 128 cut map; the
     rules scale the extents and step and raise both texture sizes by the same factor (multiples of 32), so the map
     keeps its detail per metre. The grass heap ("草" of the HeapDef) grows with the textures. The map alone draws no more
     grass (runs sq-g200 and sq-hf200): it follows the blades' reach, below.
   - **Grass distance** (values totk.grassBlades and totk.grassFar, 22 sites; fix/view, TotK Recomp's 3a44f29b, 254c87a7
     and 131d914b): every kind of grass divides its distances by the view's detail factor, so a smaller factor draws it
     further. The cells it is drawn from are three grids of 32 x 32 round the camera (f_8069df54): 62.5 m across for the
     blades, flowers and turf blades, 250 m for the crossed turf and the far rings. Past a grid's edge nothing is loaded,
     and grass that has not faded out there ends in a hard line, so each kind is held to its grid: the blades (faded out
     at 25 m) reach at most 1.25 times as far, 31.25 m; the turf, flowers and fallen pieces (24 m at the factor's own
     floor) and the nearer far ring (50.8 m) the whole range, up to 2 times. The outer ring (120 m of 125) and the grass
     cover stay the game's. TotK Recomp scales all of them by one factor.
   - **Lightning** (value totk.lightningScale, sites totk.lightningFar, totk.lightningNear, totk.lightningFlash; the
     world manager's lightning update f_8070d674, 1.4.3 main+0x62b1fc, 0x62b3d8, 0x62b51c): while the weather has
     thunder, each update draws a random number against three fixed chances per update (0.013333 a distant bolt,
     Far_Lightning 2000 m away; 0.01 a near strike's pick; 0.01 the flash flag), so above 60 fps there are more of them
     a second than the Switch 2 Edition's 60 shows. The rules multiply each chance by the frame's real time in 60 Hz
     vsyncs, at most 1: the rates per second of 60 fps at any frame rate, the game's own chances at 60 and below.
   - **Steady detail** (value totk.lodSteady, site totk.lodSteady; fix/quality, TotK Recomp's set steady,
     recomp/patches-v143.txt, 1.4.3 main+0x586954): the graphics settings setup f_806dbc00 reads a level ([entry + 0x38],
     ldr w10 at +0x68; the getters' slow paths rejoin before +0x8c) and at 8 or under walks a list that lowers the detail
     by the load (b.gt to the epilogue at +0xabc skips it, and the epilogue does not read w10). The rule raises w10 to 9
     after the strb at +0x90, just before the cmp w10, #8 that every path reaches: the walk is skipped and the detail
     stays the top one. Off by default, as in TotK Recomp (TOTK_LOD_STEADY=0).

   Settings (read at the start, Graphics > Detail, TotK only; the switches set them for a run): Shadow resolution
   (HOS_TOTK_SHADOW_RES: 0 the game's, or 1024, 1536, 2048, 3072), Shadow distance (HOS_TOTK_SHADOW_RANGE, percent,
   50..400), Grass distance (HOS_TOTK_GRASS_RANGE, percent, 100..200; HOS_TOTK_GRASS_REACH=0: its map alone, as
   before fix/view). HOS_TOTK_LIGHTNING=0: the game's chances above
   60. Steady detail (HOS_TOTK_LOD_STEADY: 0 the game's lowering under load, 1 the top detail held). */
#include "hos.h"
#include "game_settings.h"
#include "../game/game.h"
#include "totk_quality.h"
#include <stdint.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* (the values of the site table's quality rules, game/sites/sites.toml [[value]]; 0 in every build where nothing is
   set, which leaves the game's own) */
volatile uint32_t hos_totk_cascade_scale_bits = 0;     /* totk.cascadeScale: shadow range / 100, a float's bits */
volatile uint32_t hos_totk_grass_scale_bits = 0;       /* totk.grassScale: grass range / 100, a float's bits */
volatile uint32_t hos_totk_grass_map_px = 0;           /* totk.grassMapPx: the grass map's side (the game's 256) */
volatile uint32_t hos_totk_grass_cut_px = 0;           /* totk.grassCutPx: the cut map's side (the game's 128) */
volatile uint32_t hos_totk_grass_blades_bits = 0;      /* totk.grassBlades: 1 / the blades' reach, a float's bits */
volatile uint32_t hos_totk_grass_far_bits = 0;         /* totk.grassFar: 1 / the other grass's reach, a float's bits */
volatile uint32_t hos_totk_lightning_scale_bits = 0;   /* totk.lightningScale: min(vsyncs, 1), a float's bits */
volatile uint32_t hos_totk_lod_steady = 0;             /* totk.lodSteady: 9 (past the setup's cmp w10, #8) or 0 */

/* The level the steady detail raises the setup's w10 to: above the 8 its cmp tests, so its b.gt skips the walk */
#define TOTK_LOD_STEADY_LEVEL 9u

enum { RANGE_MIN = 50, RANGE_MAX = 400, GRASS_MAX = 200 };
/* The most the blades reach, in percent: 31.25 m, where their loaded cells end, of the 25 m they fade out at */
enum { GRASS_BLADES_MAX = 125 };
/* The largest sun shadow map the game itself makes (run sq-diag: one controller, four cascades, sizes from 512 to 2048
   at Lookout Landing, 2048 in one of its modes): its heap holds that, so the room is counted past it */
#define TOTK_SHADOW_GAME 2048u

/* The Shadow resolution row's sizes by its choice (0 the game's) */
static const uint32_t shadow_sizes[] = {0, 1024, 1536, 2048, 3072};

/* What the settings ask, made valid: the Shadow resolution row's choice `res_choice` (0 the game's; another number the
   game's too), the ranges clamped */
TotkQuality hos_totk_quality_from(int res_choice, int shadow_range, int grass_range, int lightning) {
    TotkQuality q = {0, 100, 100, lightning != 0, 0};
    if (res_choice > 0 && res_choice < (int)(sizeof shadow_sizes / sizeof shadow_sizes[0])) q.shadow = shadow_sizes[res_choice];
    q.shadow_range = shadow_range < RANGE_MIN ? RANGE_MIN : shadow_range > RANGE_MAX ? RANGE_MAX : shadow_range;
    q.grass_range = grass_range < 100 ? 100 : grass_range > GRASS_MAX ? GRASS_MAX : grass_range;
    return q;
}

static uint32_t f32_bits(float f) {
    uint32_t b;
    memcpy(&b, &f, 4);
    return b;
}

/* The grass textures' sides at `pct` percent: the game's 256 and 128 scaled, rounded to a multiple of 32 */
void hos_totk_grass_sizes(int pct, uint32_t *map, uint32_t *cut) {
    *map = (uint32_t)(256 * pct / 100 + 16) / 32 * 32;
    *cut = (uint32_t)(128 * pct / 100 + 16) / 32 * 32;
}

/* The grass blades' reach at a Grass distance of `pct` percent, and so the near map's size, which they grow from */
int hos_totk_grass_blades_pct(int pct) { return pct > GRASS_BLADES_MAX ? GRASS_BLADES_MAX : pct; }

/* The reach rules' values at `pct` percent: 100 / the reach, for the blades and for the rest; 0, the game's, at 100 */
void hos_totk_grass_reach(int pct, uint32_t *blades, uint32_t *rest) {
    *blades = *rest = 0;
    if (pct <= 100) return;
    *blades = f32_bits(100.0f / (float)hos_totk_grass_blades_pct(pct));
    *rest = f32_bits(100.0f / (float)pct);
}

/* The values the rules read for `q` (no store: the caller's) */
void hos_totk_quality_values(const TotkQuality *q, uint32_t *cascade, uint32_t *grass, uint32_t *map, uint32_t *cut) {
    *cascade = q->shadow_range != 100 ? f32_bits((float)q->shadow_range / 100.0f) : 0;
    *grass = *map = *cut = 0;
    if (q->grass_range != 100) {
        const int pct = hos_totk_grass_blades_pct(q->grass_range);
        *grass = f32_bits((float)pct / 100.0f);
        hos_totk_grass_sizes(pct, map, cut);
    }
}

/* KiB the dynamic texture heap needs past the game's own for a fixed sun shadow map of `n` texels a side: four layers
   of 2 bytes, three maps in flight (TotK Recomp's shadow_kib), past the game's largest, in whole MiB; 0 at or under it */
uint32_t hos_totk_shadow_heap_kib(uint32_t n) {
    if (n <= TOTK_SHADOW_GAME) return 0;
    const uint64_t more = ((uint64_t)n * n - (uint64_t)TOTK_SHADOW_GAME * TOTK_SHADOW_GAME) * 2 * 4 * 3;
    return (uint32_t)(((more + 1023) / 1024 + 1023) / 1024 * 1024);
}

/* KiB the grass heap of `kib` needs past its own with its map at `pct` percent (hos_totk_grass_blades_pct): its size times
   (pct / 100)^2 - 1, the textures' area (TotK Recomp's res_grass_heap_extra_kib), in whole MiB; 0 at 100 */
uint32_t hos_totk_grass_heap_kib(uint32_t kib, int pct) {
    if (pct <= 100) return 0;
    const uint64_t more = (uint64_t)kib * (uint64_t)(pct * pct - 10000) / 10000;
    return (uint32_t)((more + 1023) / 1024 * 1024);
}

/* (the settings at the start, read once; the values stored for the rules) */
static TotkQuality quality;
/* Every site of the grass's reach: all or none, so that no two kinds of grass that take over from each other part */
static int grass_reach_placed(void) {
    static const char *const sites[] = {
        "totk.grassBlade", "totk.grassBladeDraw", "totk.grassTurf", "totk.grassTurfDraw",
        "totk.grassTurfCross", "totk.grassTurfCrossDraw", "totk.grassFlowerLong", "totk.grassFlowerLongDraw",
        "totk.grassFlower", "totk.grassFlowerDraw", "totk.grassPetal", "totk.grassPetalDraw",
        "totk.grassChips", "totk.grassChipsDraw", "totk.grassLeaves", "totk.grassLeavesDraw",
        "totk.grassShells", "totk.grassShellsDraw", "totk.grassStones", "totk.grassStonesDraw",
        "totk.grassRingStart", "totk.grassRingEnd",
    };
    for (size_t i = 0; i < sizeof sites / sizeof sites[0]; i++)
        if (!game_site_placed(sites[i])) return 0;
    return 1;
}
static volatile int quality_state;   /* 0 not read, 1 being read, 2 read */
const TotkQuality *hos_totk_quality(void) {
    if (__atomic_load_n(&quality_state, __ATOMIC_ACQUIRE) == 2) return &quality;
    int zero = 0;
    if (__atomic_compare_exchange_n(&quality_state, &zero, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        if (hos_game_is_totk()) {
            quality = hos_totk_quality_from(HOS_SETTING_START(totk_shadow_resolution, 0), HOS_SETTING_START(totk_shadow_range, 100),
                                            HOS_SETTING_START(totk_grass_range, 100), env_on_or("HOS_TOTK_LIGHTNING", 1));
            const int shadow_site = game_site_placed("totk.shadowSize");
            const int cascade_sites = game_site_placed("totk.cascadeNear") && game_site_placed("totk.cascadeFar");
            const int grass_sites = game_site_placed("totk.grassExtent") && game_site_placed("totk.grassStep") &&
                                    game_site_placed("totk.grassMap") && game_site_placed("totk.grassCut") &&
                                    game_site_placed("totk.grassHalfExtent") && game_site_placed("totk.grassHalfHalf");
            if (!shadow_site) quality.shadow = 0;
            if (!cascade_sites) quality.shadow_range = 100;
            if (!grass_sites) quality.grass_range = 100;
            const int steady_site = game_site_placed("totk.lodSteady");
            quality.lod_steady = HOS_SETTING_START(totk_lod_steady, 0) != 0 && steady_site;
            __atomic_store_n(&hos_totk_lod_steady, quality.lod_steady ? TOTK_LOD_STEADY_LEVEL : 0u, __ATOMIC_RELAXED);
            if (quality.lod_steady) hos_log("totk: detail held at its top level, not lowered under load (Steady detail)");
            else if (!steady_site) hos_log("totk: no totk.lodSteady site: the detail is lowered under load as the game does");
            uint32_t cascade, grass, map, cut;
            hos_totk_quality_values(&quality, &cascade, &grass, &map, &cut);
            __atomic_store_n(&hos_totk_cascade_scale_bits, cascade, __ATOMIC_RELAXED);
            __atomic_store_n(&hos_totk_grass_scale_bits, grass, __ATOMIC_RELAXED);
            __atomic_store_n(&hos_totk_grass_map_px, map, __ATOMIC_RELAXED);
            __atomic_store_n(&hos_totk_grass_cut_px, cut, __ATOMIC_RELAXED);
            uint32_t blades = 0, rest = 0;
            const int reach = env_on_or("HOS_TOTK_GRASS_REACH", 1) && grass_reach_placed();
            if (reach) hos_totk_grass_reach(quality.grass_range, &blades, &rest);
            __atomic_store_n(&hos_totk_grass_blades_bits, blades, __ATOMIC_RELAXED);
            __atomic_store_n(&hos_totk_grass_far_bits, rest, __ATOMIC_RELAXED);
            if (quality.shadow) hos_log("totk: sun shadow map %ux%u (Shadow resolution)", quality.shadow, quality.shadow);
            else hos_log("totk: sun shadow map sized by the game%s", shadow_site ? "" : " (no totk.shadowSize site)");
            if (quality.shadow_range != 100)
                hos_log("totk: shadow cascades end at %d %% of the game's distances (Shadow distance)", quality.shadow_range);
            if (quality.grass_range != 100) {
                const int near_pct = hos_totk_grass_blades_pct(quality.grass_range);
                hos_log("totk: grass map %g m, textures %ux%u and %ux%u (Grass distance %d %%)", 62.5 * near_pct / 100,
                        map, map, cut, cut, quality.grass_range);
                if (reach) hos_log("totk: grass blades reach x%.2f, turf and flowers x%.2f, the nearer far ring fades out at %.0f m",
                                   near_pct / 100.0, quality.grass_range / 100.0, 50.8 * quality.grass_range / 100);
                else hos_log("totk: the grass's reach is the game's (HOS_TOTK_GRASS_REACH=0, or a site of it not placed)");
            }
            hos_log("totk: lightning above 60 fps %s", quality.lightning ? "at the rates of 60 fps" : "at the game's chances per frame (HOS_TOTK_LIGHTNING=0)");
        } else {
            quality = (TotkQuality){0, 100, 100, 0, 0};
        }
        __atomic_store_n(&quality_state, 2, __ATOMIC_RELEASE);
    }
    while (__atomic_load_n(&quality_state, __ATOMIC_ACQUIRE) != 2) {}
    return &quality;
}

/* (host/totk_frame.c, at each present that steps the game) The frame's real time in 60 Hz vsyncs (0: the game's own
   step): the lightning chances' scale, min(vsyncs, 1); 0 (the game's chances) at the game's own step, at 60 fps (a frame
   within 5 % of a vsync: the mean of 60 fps presents wobbles around 1, run sq-r0) or slower, or with the rule off */
uint32_t hos_totk_lightning_bits(float vsyncs, int on) {
    if (!on || !(vsyncs > 0.0f) || vsyncs > 0.95f) return 0;
    return f32_bits(vsyncs);
}
void hos_totk_lightning_step(float vsyncs) {
    const uint32_t bits = hos_totk_lightning_bits(vsyncs, hos_totk_quality()->lightning);
    if (__atomic_load_n(&hos_totk_lightning_scale_bits, __ATOMIC_RELAXED) != bits) {
        static int told;   /* (the present thread's: the first scale under 1 said once) */
        if (bits && !told) told = 1, hos_log("totk: lightning chances scaled by %.2f (%.0f fps)", vsyncs, 60.0 / vsyncs);
        __atomic_store_n(&hos_totk_lightning_scale_bits, bits, __ATOMIC_RELAXED);
    }
}

/* (the site totk.shadowSize, f_80948d88 before its add w14, w14, #7) The controller's size for this frame's cascades in
   w14: the fixed size in its place. The game's own sizes are logged as they first come (up to 8), to see what it asks.
   One controller, the sun's four cascades, reaches it (run sq-diag). A worker's site */
int hos_site_totk_shadow_size(Ctx *c) {
    const uint32_t game = (uint32_t)c->x[14];
    static uint32_t seen[8];
    static volatile int nseen;
    if (__atomic_load_n(&nseen, __ATOMIC_RELAXED) < 8) {
        int known = 0;
        for (int i = 0; i < nseen && i < 8; i++) known |= seen[i] == game;
        if (!known) {
            const int k = __atomic_fetch_add(&nseen, 1, __ATOMIC_RELAXED);
            if (k < 8) {
                seen[k] = game;
                hos_log("totk: the sun shadow controller asked a %u-texel map", game);
            }
        }
    }
    const uint32_t fixed = hos_totk_quality()->shadow;
    if (fixed) c->x[14] = fixed;   /* (a W write: the upper half zero) */
    return 0;
}
