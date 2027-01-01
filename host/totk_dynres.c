/* (totk) TotK's 3D at the Render resolution's share of a picture over 2560x1440, and its dynamic resolution held at
   100 % (fix/dynres): the game's own FXAA on every frame, on a scene as large as asked.

   The scene's size. The renderer sets its render size once (f_806db348, the counterpart of 1.4.3's main+0x585da0):
   the picture from the display configuration, and the scene as the smaller of the picture and the scene buffer's own
   size (1.4.3 took the buffer's alone). That buffer is 2560x1440 whatever the picture: at a 4K picture the 3D was drawn
   at 2560x1440 at any Render resolution and scaled up by the FXAA draw (runs dynres-4k-before/-after: the G-buffer and
   light passes 2560x1440, the FXAA pass 3840x2160). The site totk.sceneLimit raises the buffer's size to the scene
   host/totk_display.c wants (the Render resolution's share of the picture), so the game draws that and makes its targets
   that size (run dynres-limtest: every scene pass 3840x2160). HOS_TOTK_SCENE_LIMIT=0: the game's 2560x1440 limit.

   The dynamic resolution.

   TotK's renderer asks its dynamic resolution controller once a frame (f_806d8580, called from the graphics manager's
   frame update f_806d67a8 with the controller at +0xb40) for the 3D scene's scale. The controller predicts the frame's cost
   from a model tuned for the Switch 2's GPU (fixed costs plus terms in (scene width / 2048)^2, the budget left then
   divided by (scene width / 2560)^2, the width at +0x110; and a regression over the last 24 frames' results, a ring
   at +0x20 with its index at +0x28; 1.4.3's divides by 1600 where this build has 2560 and 2048), picks a
   tier (its id at +0x134, the list of tiers at +0x150, each entry's scale at +0x4) and returns the tier's scale in
   the low word of x0 (bit 33 set: the tier did not change). The renderer stores scale * scene width / picture width
   at +0xe1c and draws the scene at that share.

   That model was made for the console's GPU, not the PC's: the tiers seen are 0.9, 0.8, 0.75 and 0.625 (a 3840-wide
   scene: four steps during one load), and on 1.2.1 a scene wider than about 2,970 stepped down every frame (TotK
   Recomp's measurement). Below 100 % the game also ends its frame another way: a copy shader scales the scene to the
   picture where at 100 % its FXAA draw does it (TotK Recomp runtime/vk_dlaa.c, the comment at FXAA_FS;
   runtime/resolution.c res_dynres_live: a frame log on 1.4.3), so those frames had no anti-aliasing and a smaller scene.

   TotK Recomp's patch set `fixres` (MIT, Copyright (c) 2026 Valiantsin Dzerakh; after MacNativeGames'
   patch_fixed_res; 1.4.3 main+0x5848a8) makes the scale 1.0 at the controller's one epilogue, `mov w9, w23` before
   `orr x0, x8, x9`. The Switch 2 controller is the same function (its prologue, ring, regression and tier lookup
   unchanged; only the cost model's constants differ), so the same is done here at the site totk.dynresScale, after
   that `mov w9, w23` (f_806d8580+0x60c): w9 = 1.0. Every path of the controller leaves through it.

   HOS_TOTK_FIXRES=0: the game's own stepping. Each change of the tier the game picked is logged (the first 20, then
   every 600th), so a run's log shows what was held. */
#include "hos.h"
#include "game_host.h"   /* (rx_capabilities) */
#include <stdint.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

enum { DYNRES_ONE = 0x3f800000 };   /* (1.0f's bits) */
int hos_totk_display_on(void);                         /* (host/totk_display.c) */
int hos_totk_scene_auto(void);
void hos_totk_scene_now(uint32_t *w, uint32_t *h);

/* 1 when the scale is held at 1.0 (TotK and the switch on), decided once */
int totk_dynres_held(void) {
    static int on = -1;
    if (on < 0) {
        const int totk = hos_game_is_totk();
        on = totk && env_on_or("HOS_TOTK_FIXRES", 1);
        if (totk)
            hos_log("totk: dynamic resolution %s", on ? "held at 100 % (the game's FXAA scales the scene on every frame)"
                                                      : "the game's own (HOS_TOTK_FIXRES=0)");
    }
    return on;
}

/* The scale the controller returns in its low word: the tier's, or 1.0 when held. `tier_bits` is the tier's scale
   as a float's bits (w23 at the epilogue). */
uint32_t totk_dynres_scale(uint32_t tier_bits, int held) {
    return held ? DYNRES_ONE : tier_bits;
}

/* (the site totk.dynresScale, f_806d8580 after `mov w9, w23` at its epilogue) the tier's scale in w9, the controller
   in x19 (restored by the next instruction) */
int hos_site_totk_dynres(Ctx *c) {
    const int held = totk_dynres_held();
    const uint32_t tier = (uint32_t)c->x[9];
    static uint32_t last = DYNRES_ONE;
    static uint64_t changes;
    if (tier != last) {
        last = tier;
        changes++;
        if (changes <= 20 || changes % 600 == 0) {
            float f;
            memcpy(&f, &tier, 4);
            const int32_t id = (int32_t)*(const uint32_t *)GP(c->x[19] + 0x134);
            hos_log("totk: dynamic resolution: the game picked tier %d, scale %.3f%s (change %llu)", id, (double)f,
                    held && tier != DYNRES_ONE ? ", held at 1.000" : "", (unsigned long long)changes);
        }
    }
    c->x[9] = totk_dynres_scale(tier, held);
    return 0;
}

/* The scene buffer's size the renderer is given: the wanted scene (the Render resolution's share of the picture,
   host/totk_display.c), larger or smaller than the game's buffer; the buffer's own when nothing is wanted, and when `exact`
   is 0 and the buffer holds the wanted scene already (Auto on a discrete card: see scene_exact). The game then draws the
   smaller of this and the picture. Only raised before issue 41: a 1440x810 or 960x544 scene of a 1920x1080 picture was
   drawn at 1920x1080, as the 2560x1440 buffer held it, so the row did nothing at pictures up to 2560x1440. */
void totk_scene_limit(uint32_t bw, uint32_t bh, uint32_t want_w, uint32_t want_h, int exact, uint32_t *w, uint32_t *h) {
    *w = bw, *h = bh;
    if (!want_w || !want_h || (!exact && bw >= want_w && bh >= want_h)) return;
    *w = exact || bw <= want_w ? want_w : bw, *h = exact || bh <= want_h ? want_h : bh;
}

/* 1 when the scene is drawn at the wanted size even where that is smaller than the game's buffer: a share chosen on the
   Render resolution row, and Auto on an integrated GPU (the Steam Deck), where the game's 3/4 of the picture is what it can
   draw. Auto on a discrete card keeps the size it had: the picture's, up to 2560x1440 */
static int scene_exact(void) {
    static LsCapabilities caps;   /* (33 KB: not for a game thread's stack; the site runs on one thread at a time) */
    static int integrated = -1;
    if (!hos_totk_scene_auto()) return 1;
    if (integrated < 0) {
        if (!rx_capabilities(&caps)) return 0;   /* (the renderer not there yet: asked again) */
        integrated = (caps.has & LS_CAP_LAPTOP) != 0;
    }
    return integrated;
}

/* 1 when the scene buffer's limit is set to the wanted scene (TotK's picture made by host/totk_display.c, and the
   switch on), decided once */
static int scene_limit_on(void) {
    static int on = -1;
    if (on < 0) {
        on = hos_game_is_totk() && hos_totk_display_on() && env_on_or("HOS_TOTK_SCENE_LIMIT", 1);
    }
    return on;
}

/* (the site totk.sceneLimit, f_806db348 before `cmp w9, w12`) the renderer setting its render size: the picture from the
   display configuration in w9 x w10, the scene buffer in w12 x w11; the game draws the scene at the smaller of the two
   (then times the dynamic resolution's scale) and makes its targets that size. The buffer is 2560x1440 whatever the
   picture (the Switch 2's largest), so a 4K picture's scene was 2560x1440 at any Render resolution, scaled up by the
   FXAA draw, and a smaller picture's scene was the whole picture. Set here to the wanted scene; each change is logged. */
int hos_site_totk_scene_limit(Ctx *c) {
    static uint64_t last;
    const uint32_t pw = (uint32_t)c->x[9], ph = (uint32_t)c->x[10], bw = (uint32_t)c->x[12], bh = (uint32_t)c->x[11];
    uint32_t want_w = 0, want_h = 0, w = bw, h = bh;
    if (scene_limit_on()) {
        hos_totk_scene_now(&want_w, &want_h);
        totk_scene_limit(bw, bh, want_w, want_h, scene_exact(), &w, &h);
    }
    const uint64_t key = (uint64_t)pw << 48 ^ (uint64_t)ph << 32 ^ (uint64_t)bw << 16 ^ bh;
    if (key != last) {
        last = key;
        hos_log("totk: render size: picture %ux%u, scene buffer %ux%u%s, the scene %ux%u", pw, ph, bw, bh,
                w != bw || h != bh ? " (set to the Render resolution's share)" : "", w < pw ? w : pw, h < ph ? h : ph);
    }
    c->x[12] = w, c->x[11] = h;
    return 0;
}
