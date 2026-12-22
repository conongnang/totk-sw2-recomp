/* (totk) Clear fog: TotK's distance fog, scatter fog, height fog, volumetric fog and bloom lightened, in three presets.

   The idea and the presets' names are those of TotK Clarity Patcher (https://github.com/TromptZ/
   Zelda-Tears-of-the-Kingdom-Clarity-Patcher), which writes factors into copies of the game's environment palettes
   (Pack/EnvPalette.pack.zs, Pack/CavePalette.pack.zs). None of its code is here: this file multiplies the values where
   the game reads them out of the loaded palettes, so no game file changes and a press in the menu shows at once.
   The factors are stronger than the patcher's, whose strongest was hardly to be seen:

   - the haze over far land is mostly the sky model's scatter fog (agl::sky's scatter_fog_density), which it leaves alone;
   - a palette's FogStart can be below zero (-50 in Hyrule Field), and a factor then brings the fog nearer.

   The world's environment update (6fc84352: f_807973c0) asks for a palette's value by its id and blends the answers
   (time of day, weather, area). The sites wrap the functions that answer (game/sites/sites.toml, totk.palette*):

   - f_807a6104, the surface palette's numbers (game__wm__ResEnvPalette): 3 FogStart (+148), 4 FogEnd (+144),
     39 BloomIntensity (+116);
   - f_806ab568, its colours, in s0..s3: 7 YFogColor, the height fog, whose strength is its alpha; 43 VolumeMaskColor
     with VolumeMaskIntensity (+212) as the alpha;
   - f_807a48b4, f_807a4c10 and f_8229124c, the cave palette's numbers (game__wm__CavePalette, the Depths' too):
     21 the scatter fog's density, the surface's too (its colour is the sky's, which this leaves as it is),
     57 CalcVolumeMaskIntencity (+60), 62 BloomIntencity (+52), 63 FogStart (+108), 64 FogEnd (+100). These call one
     another with the same id, so the outermost one alone scales.

   Every blend of these answers is linear, so scaling the answers gives what scaled palettes would (but for a
   FogStart below zero). FogEnd grows by more than FogStart in each preset, so the fog's end stays beyond its start. */
#include "hos.h"
#include "game_settings.h"
#include <stdint.h>
#include <string.h>

typedef void (*FogBody)(Ctx *);

/* The presets' factors: the surface's (fog end, fog start, height fog, volume mask, bloom), then the caves' and the
   Depths' (fog end, volume mask, bloom), then the scatter fog's density everywhere. Row 0 is the game's own */
typedef struct { float end, start, height, mask, bloom, cave_end, cave_mask, cave_bloom, scatter; } FogPreset;
static const FogPreset PRESETS[] = {
    {1.0f, 1.0f, 1.00f, 1.00f, 1.00f, 1.0f, 1.00f, 1.00f, 1.00f},
    {4.0f, 1.3f, 0.50f, 0.60f, 0.75f, 2.0f, 0.75f, 0.75f, 0.65f},      /* Subtle */
    {10.0f, 1.8f, 0.20f, 0.30f, 0.50f, 5.0f, 0.40f, 0.55f, 0.33f},     /* Balanced */
    {1000.0f, 2.5f, 0.00f, 0.00f, 0.35f, 1000.0f, 0.00f, 0.40f, 0.00f},   /* Crystal Clear: no fog */
};

/* The preset the menu's row asks for, NULL for the game's own fog */
static const FogPreset *fog_preset(void) {
    const int n = HOS_SETTING(fog_clarity, 0);
    return n > 0 && n < (int)(sizeof PRESETS / sizeof *PRESETS) ? &PRESETS[n] : NULL;
}

/* What a surface palette's number `id` is multiplied by */
static float fog_env_factor(const FogPreset *p, uint32_t id) {
    return id == 3 ? p->start : id == 4 ? p->end : id == 39 ? p->bloom : 1.0f;
}

/* What the alpha of a surface palette's colour `id` is multiplied by */
static float fog_colour_factor(const FogPreset *p, uint32_t id) {
    return id == 7 ? p->height : id == 43 ? p->mask : 1.0f;
}

/* What a cave palette's number `id` is multiplied by */
static float fog_cave_factor(const FogPreset *p, uint32_t id) {
    return id == 21 ? p->scatter : id == 57 ? p->cave_mask : id == 62 ? p->cave_bloom : id == 64 ? p->cave_end : 1.0f;
}

/* Register s<n> multiplied by `by`, or, for a distance to move `away`, divided when below zero. As every write of an s
   register, the rest of the vector is zero */
static void fog_scale(Ctx *c, int n, float by, int away) {
    uint32_t bits = (uint32_t)c->vreg[n][0];
    float f;
    if (by == 1.0f) return;
    memcpy(&f, &bits, 4);
    f = away && f < 0.0f ? f / by : f * by;
    memcpy(&bits, &f, 4);
    c->vreg[n][0] = bits;
    c->vreg[n][1] = 0;
}

void hos_totk_palette_number(Ctx *c, FogBody body) {
    const uint32_t id = (uint32_t)c->x[1];
    const FogPreset *p = fog_preset();
    body(c);
    if (p) fog_scale(c, 0, fog_env_factor(p, id), id == 3);
}

void hos_totk_palette_colour(Ctx *c, FogBody body) {
    const uint32_t id = (uint32_t)c->x[1];
    const FogPreset *p = fog_preset();
    body(c);
    if (p) fog_scale(c, 3, fog_colour_factor(p, id), 0);
}

void hos_totk_cave_number(Ctx *c, FogBody body) {
    static __thread int inside;   /* (how many of the cave's three functions this thread is in) */
    const uint32_t id = (uint32_t)c->x[1];
    const FogPreset *p = fog_preset();
    inside++;
    body(c);
    if (--inside == 0 && p) fog_scale(c, 0, fog_cave_factor(p, id), 0);
}
