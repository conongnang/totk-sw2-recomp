/* (totk) TotK's screen shape and resolution: the picture the game composes (its canvas, the window's crop) at the Insert
   menu's Output resolution and the screen's shape, the 3D camera's aspect ratio and field of view for it, and the full
   map's names and icons over the whole screen. The HUD and menus' layouts for another shape are host/totk_layout.c's.

   The method is TotK Recomp's (runtime/resolution.c and the patch sets output, scene, aspect, fov and mapview of
   recomp/patches-v143.txt; MIT, Copyright (c) 2026 Valiantsin Dzerakh, after MacNativeGames games/totk/runtime/
   game_patches_v143.c, MIT, Copyright (c) 2026 MacNativeGames contributors). Its Switch 1 1.4.3 sites, found again in the
   Switch 2 main (build 6fc84352) by their code's shape: each is a site of the site table under TotK's build
   (game/sites/sites.toml, the fix/display block), its C callback here.

   - The picture. TotK's display settings object (f_80d72a28) makes its picture size {2560, 1440} (+0xb68: the frame's
     canvas, the window's crop, what the UI's 1920x1080 grid is mapped onto) and its scene size {1920, 1080} (+0xb70: the
     3D's size at 100 %, which the game's dynamic resolution steps down from and its upscaler scales to the picture).
     totk.canvasSize and totk.sceneSize put the host's picture there and the scene: at the Render resolution row's
     share of the picture (read at the start: 100 %, 75 %... of it; HOS_TOTK_SCENE_PCT up to 200 % supersamples), or
     at Auto the game's own 3/4 of it, which the game's dynamic resolution steps down from; and
     totk.windowSize grows nnMain's window of 3840x2160 textures when the picture is larger. The picture is the Output
     resolution's (host/nn_applet.c hos_output_size), widened or narrowed to the screen's shape as Longshot's widescreen
     picture is (host/hos_wide_size.h: the Aspect ratio row, HOS_ASPECT, an Output resolution of a shape of its own).
   - The camera. Its aspect ratio is a copy of 16:9 that the camera update and setup store in sead's perspective
     projection (+0xb0), and two viewport routines divide a viewport's width by its height for it: totk.cameraAspect,
     totk.cameraAspectSetup, totk.viewportAspect, totk.viewportAspectOther put the picture's ratio in place of a ratio of
     16:9 (within 1 %), so a 21:9 picture shows more of the world at the sides with the vertical view kept (Hor+).
   - The field of view. totk.cameraFov and totk.cameraFovSetup multiply the camera's vertical angle (+0xa0, then the
     sin / cos / tan of its half) by the factor: the Field of view slider (system/fov's field_of_view, read by name
     because TotK's camera is not the one that mod's camera service drives), and for a picture narrower than 16:9 Vert+:
     the factor that keeps the 16:9 width, 2 atan(tan(v/2) * (16/9) / aspect) / v with v = 51.2 degrees, the game's own
     vertical angle as TotK Recomp measured it on 1.4.3. HOS_TOTK_VERT_PLUS=0: Hor- (the narrower shape shows less at the
     sides); HOS_TOTK_FOV=<percent> over the slider.
   - The full map. Its seven view tests draw an icon group only within +-960 x +-540 of the map's centre (the 1920x1080
     layout's half size, movz of the floats' bits): with the map as wide as the screen the groups past the middle 16:9
     were missing. The totk.map* sites put the screen's half size in the layout's units in place.

   HOS_TOTK_DISPLAY=0: the game's own picture (2560x1440, 16:9, shown whole in bars on another shape) and camera. */
#include "hos.h"
#include "hos_wide_size.h"
#include "game_settings.h"
#include "../game/game.h"
#include "../gpu/vk/vk_api.h"   /* (HOS_OPT_GAME_SCENE and its kin: the FPS counter footer's sizes) */
void rx_option_set(int id, int value);   /* (host/rx_backend.c) */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

#define SIXTEEN_NINE (16.0 / 9.0)
#define GAME_W 2560u
#define GAME_H 1440u
#define WINDOW_W 3840u
#define WINDOW_H 2160u
#define VERT_PLUS_V (51.2 * 3.14159265358979 / 180)

/* The picture this run draws, decided once at the start (hos_totk_display_start), before the game makes its targets */
static struct {
    int on;                   /* the sites are placed and HOS_TOTK_DISPLAY is not 0 */
    uint32_t pw, ph;          /* the picture (the canvas); the game's 2560x1440 when nothing changes */
    uint32_t sw, sh;          /* the scene at 100 %: 3/4 of the picture, as the game's 1920x1080 of 2560x1440 */
    float ratio;              /* pw / ph */
    int shaped;               /* the picture is not 16:9 (more than 1 % off) */
    float half_w, half_h;     /* the full map's view bounds: the screen's half size in the 1920x1080 layout's units */
    float vert_plus;          /* the factor of Vert+ for a picture narrower than 16:9, else 1 */
    int scene_pct;            /* the scene's share of the picture in percent; 0 the game's own 3/4 */
} P = {0, GAME_W, GAME_H, 1920, 1080, (float)SIXTEEN_NINE, 0, 960, 540, 1, 0};

/* The scene's share of the picture in percent for the Render resolution row's value `row` (game/settings_abi.h
   resolution: 0 Auto, else upscaler_rows.h kPercent's step) and HOS_TOTK_SCENE_PCT (`forced`, 25 to 200; 0 unset):
   0 for the game's own scene, 3/4 of the picture (Auto: the game's dynamic resolution steps it down) */
int hos_totk_scene_percent(int row, int forced) {
    static const int percent[] = {0, 100, 75, 67, 50, 58, 33, 42, 83, 92};
    if (forced) return forced < 25 ? 25 : forced > 200 ? 200 : forced;
    return row > 0 && row < (int)(sizeof percent / sizeof *percent) ? percent[row] : 0;
}

/* The scene for a picture pw x ph at `pct` percent of it (0: the game's 3/4), each side a multiple of 8 and at most
   8192, at most 7680 x 4320's pixels (a 200 % scene of a 4K picture is held there, its shape kept) */
void hos_totk_scene_size(uint32_t pw, uint32_t ph, int pct, uint32_t *sw, uint32_t *sh) {
    double w = pct ? pw * pct / 100.0 : pw * 0.75, h = pct ? ph * pct / 100.0 : ph * 0.75;
    const double most = 7680.0 * 4320.0;
    if (w * h > most) { const double f = sqrt(most / (w * h)); w *= f, h *= f; }
    if (w > 8192) h *= 8192 / w, w = 8192;
    if (h > 8192) w *= 8192 / h, h = 8192;
    *sw = (uint32_t)(w / 8 + 0.5) * 8, *sh = (uint32_t)(h / 8 + 0.5) * 8;
    if (!pct) *sh = ph * 3 / 4;   /* (the game's own: 1080 of 1440) */
}

/* (the field of view's factor as a float's bits, the camera sites read it: 1.0 the game's) */
static volatile uint32_t fov_bits = 0x3f800000;

int hos_totk_display_on(void) { return P.on; }
float hos_totk_picture_ratio(void) { return P.shaped ? P.ratio : 0.0f; }
void hos_totk_picture_size(uint32_t *w, uint32_t *h) { *w = P.pw, *h = P.ph; }
void hos_totk_scene_now(uint32_t *w, uint32_t *h) { *w = P.sw, *h = P.sh; }   /* (the scene at 100 %: host/totk_heap.c) */

int hos_totk_scene_auto(void) { return P.scene_pct == 0; }   /* (Auto: no share chosen: host/totk_dynres.c) */

/* The picture for the screen's shape `want` (0: not known) at the Output resolution ow x oh: TotK's own when it is
   2560x1440 of 16:9. Logs it. Called by host/hos_main.c at the start, where Longshot's widescreen picture is decided */
void hos_totk_display_start(double want, uint32_t ow, uint32_t oh) {
    if (!hos_game_is_totk()) return;
    const int placed = game_site_placed("totk.canvasSize") && game_site_placed("totk.sceneSize") &&
                       game_site_placed("totk.windowSize");
    if (!placed || !env_on_or("HOS_TOTK_DISPLAY", 1)) {
        hos_log("totk: display: the game's own picture, 2560x1440 (%s)",
                placed ? "HOS_TOTK_DISPLAY=0" : "this build places no TotK picture site");
        return;
    }
    P.on = 1;
    if (!ow || !oh) ow = GAME_W, oh = GAME_H;
    if (hos_output_own_shape(ow, oh)) want = (double)ow / oh;
    unsigned pw = ow, ph = oh;
    if (want > SIXTEEN_NINE * 1.01 || (want > 1.0 && want < SIXTEEN_NINE * 0.99))
        hos_wide_picture(ow, oh, hos_wide_clamp(want), hos_wide_max_px(), &pw, &ph);
    P.pw = pw & ~7u, P.ph = ph & ~7u;
    {   /* (the scene: the Render resolution row's share of the picture, or the game's own 3/4 at Auto) */
        int pct = hos_totk_scene_percent(HOS_SETTING_START(resolution, 0), env_int("HOS_TOTK_SCENE_PCT", 0));
        hos_totk_scene_size(P.pw, P.ph, pct, &P.sw, &P.sh);
        P.scene_pct = pct;
    }
    P.ratio = (float)P.pw / (float)P.ph;
    P.shaped = hos_output_own_shape(P.pw, P.ph);
    P.half_w = (float)(960.0 * fmax(1.0, P.ratio / SIXTEEN_NINE));
    P.half_h = (float)(540.0 * fmax(1.0, SIXTEEN_NINE / P.ratio));
    if (P.shaped && P.ratio < SIXTEEN_NINE && env_on_or("HOS_TOTK_VERT_PLUS", 1)) {
        const double k = SIXTEEN_NINE / P.ratio, v = VERT_PLUS_V;
        P.vert_plus = (float)(2 * atan(tan(v / 2) * k) / v);
    }
    if (P.shaped) {   /* (the window's first shape and the present's: host/display.c, the renderer's aspect_ratio) */
        extern float hos_aspect_ratio;
        hos_aspect_ratio = P.ratio;
    }
    hos_log("totk: display: picture %ux%u (%.4f%s), scene %ux%u (%s)%s", P.pw, P.ph, P.ratio,
            P.shaped ? ", the camera, the HUD and the map at that shape" : ", 16:9", P.sw, P.sh,
            P.scene_pct ? "the Render resolution's share of the picture" : "Auto: the game's 3/4 of the picture, which its dynamic resolution steps down from",
            P.vert_plus != 1 ? ", Vert+" : "");
}

/* Each present (host/nn_vi.c, the present's thread): the field of view's factor from its slider, read every half second */
void hos_totk_display_presented(void) {
    if (!P.on) return;
    static unsigned n;
    static int shown = -1;
    if (n++ % 30) return;
    {   /* (the FPS counter's footer: the 3D's size and the picture it is upscaled to, as the renderer cannot tell TotK's own
           upscale pass from its other draws; sent every half second, so a renderer started or restarted later has them) */
        rx_option_set(HOS_OPT_GAME_SCENE, (int)(P.sw << 16 | P.sh));
        rx_option_set(HOS_OPT_GAME_PICTURE, (int)(P.pw << 16 | P.ph));
        rx_option_set(HOS_OPT_GAME_SCENE_AUTO, P.scene_pct == 0);
    }
    int pct = env_int("HOS_TOTK_FOV", 0);
    if (pct <= 0) pct = game_setting_get("field_of_view");
    if (pct < 50 || pct > 150) pct = 100;
    const float k = (float)pct / 100.0f * P.vert_plus;
    uint32_t bits;
    memcpy(&bits, &k, 4);
    __atomic_store_n(&fov_bits, bits, __ATOMIC_RELAXED);
    if (pct != shown) {
        shown = pct;
        hos_log("totk: display: field of view %d %% of the game's%s (factor %.4f)", pct, P.vert_plus != 1 ? ", Vert+" : "", k);
    }
}

static inline uint64_t size_word(uint32_t w, uint32_t h) { return (uint64_t)h << 32 | w; }

static inline float sreg(const Ctx *c, int n) {
    float v;
    memcpy(&v, &c->vreg[n][0], 4);
    return v;
}
static inline void set_sreg(Ctx *c, int n, float v) {   /* (a scalar write clears the rest of the register, as the load did) */
    uint32_t bits;
    memcpy(&bits, &v, 4);
    c->vreg[n][0] = bits, c->vreg[n][1] = 0;
}

/* (the site totk.canvasSize, f_80d72a28 after its movk x9) the picture in x9 */
int hos_site_totk_canvas(Ctx *c) {
    if (P.on && c->x[9] == size_word(GAME_W, GAME_H)) c->x[9] = size_word(P.pw, P.ph);
    return 0;
}

/* (the site totk.sceneSize, f_80d72a28 after its movk x11) the scene at 100 % in x11 */
int hos_site_totk_scene(Ctx *c) {
    if (P.on && c->x[11] == size_word(1920, 1080)) c->x[11] = size_word(P.sw, P.sh);
    return 0;
}

/* (the site totk.windowSize, f_80c2b0e0 after its movk x8) the window's textures large enough for the picture */
int hos_site_totk_window(Ctx *c) {
    if (P.on && c->x[8] == size_word(WINDOW_W, WINDOW_H))
        c->x[8] = size_word(P.pw > WINDOW_W ? P.pw : WINDOW_W, P.ph > WINDOW_H ? P.ph : WINDOW_H);
    return 0;
}

/* (the sites totk.cameraAspect, totk.cameraAspectSetup, totk.viewportAspect, totk.viewportAspectOther) a ratio of 16:9
   in s0 becomes the picture's; any other ratio (a square capture, a picture of its own) stays */
int hos_site_totk_aspect(Ctx *c) {
    if (!P.shaped) return 0;
    const float r = sreg(c, 0);
    if (fabsf(r - (float)SIXTEEN_NINE) < 0.0178f) set_sreg(c, 0, P.ratio);
    return 0;
}

/* (the sites totk.cameraFov, totk.cameraFovSetup) the camera's vertical angle in s0 times the factor */
int hos_site_totk_fov(Ctx *c) {
    const uint32_t bits = __atomic_load_n(&fov_bits, __ATOMIC_RELAXED);
    if (bits == 0x3f800000) return 0;
    float k;
    memcpy(&k, &bits, 4);
    set_sreg(c, 0, sreg(c, 0) * k);
    return 0;
}

/* A map view bound just made in w<n> (+-960.0 or +-540.0 as a float's bits): the screen's half size, the same sign */
static void map_bound(Ctx *c, int n) {
    if (!P.shaped) return;
    float v;
    const uint32_t w = (uint32_t)c->x[n];
    memcpy(&v, &w, 4);
    const float a = fabsf(v);
    const float to = a == 960.0f ? P.half_w : a == 540.0f ? P.half_h : 0.0f;
    if (to == 0.0f) return;
    const float out = v < 0 ? -to : to;
    uint32_t bits;
    memcpy(&bits, &out, 4);
    c->x[n] = bits;
}
int hos_site_totk_map_w8(Ctx *c) { map_bound(c, 8); return 0; }
int hos_site_totk_map_w10(Ctx *c) { map_bound(c, 10); return 0; }
