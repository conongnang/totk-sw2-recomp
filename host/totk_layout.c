/* (totk) TotK's HUD and menu layouts for a picture of another shape than 16:9 (host/totk_display.c decides the picture).

   The game lays its UI out on a 1920x1080 grid and maps that grid onto its canvas, so on a 21:9 picture every layout
   came out 34 % too wide and on a 16:10 one 11 % too tall. The layouts are in one archive, UI/LayoutArchive/
   Common.Product.140.Nin_Ounce_NVN2.blarc.zs (a SARC of BFLYT layouts and BFLAN animations in a zstd frame): when the
   game opens it, it is served rewritten (host/nn_fs.c OpenFile asks hos_ultrawide_redirect): each layout's root pane
   scaled back to 16:9 on the stretched axis, the backgrounds that cover the screen stretched back, the HUD's parts moved
   out to the screen's corners (wider) or its top and bottom edges (narrower), the full map and the loading screen's map
   as wide as the screen, the markers the game places over the world kept on their targets. Every edit is in place (no
   size changes, so the resource size table holds), written as a zstd frame of raw blocks (host/zs.c hos_zs_write) to the
   game folder's cache/totk-layout/<w>x<h>/, once a run.

   The edits are TotK Recomp's tools/ultrawide_layout.py (MIT, Copyright (c) 2026 Valiantsin Dzerakh; adapted from
   MacNativeGames games/totk/scripts/ultrawide_layout.py, MIT, Copyright (c) 2026 MacNativeGames contributors; its pane
   list and distances are the ones the community TOTK-Ultrawide mod found, only those values taken), ported to C. Each
   pane is found by name and each field and animation key must hold the value the edit expects at 16:9 before it is
   written; one that does not (a layout the Switch 2 Edition changed, a mod's) is left as it is and counted in the log,
   as that tool does with a mod's archive.

   The button prompts change the same archive (host/prompts_totk.c): put into the rewritten one, and served alone for a
   16:9 picture.

   HOS_TOTK_LAYOUT=0: the game's own layouts (stretched across a wider picture). HOS_TOTK_HUD_WIDTH=21:9 or 16:9 keeps the
   HUD in that middle area of a wider picture (TotK Recomp's hud_width); full (the default) puts it at the screen's
   edges. */
#include "hos.h"
#include "hos_paths.h"
#include "../game/game.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

int hos_totk_display_on(void);
float hos_totk_picture_ratio(void);
void hos_totk_picture_size(uint32_t *w, uint32_t *h);
uint8_t *hos_zs_read_romfs(const char *rel, size_t *n, size_t limit);
int hos_zs_write(const char *path, const uint8_t *data, size_t n);
#include "prompts_totk.h"   /* (the button prompts change the same archive) */

#define SIXTEEN_NINE (16.0 / 9.0)
#define OFF 10000.0   /* (moves a pane out of sight: its shipped value is not checked) */

static uint32_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static float rdf(const uint8_t *p) { float f; memcpy(&f, p, 4); return f; }
static void wrf(uint8_t *p, float f) { memcpy(p, &f, 4); }

/* ---- the archive: SARC members by name */
typedef struct { const char *name; size_t lo, hi; } Member;
typedef struct { uint8_t *p; size_t n; Member *m; int count; } Archive;

static int sarc_open(Archive *a) {
    const uint8_t *d = a->p;
    if (a->n < 0x20 || memcmp(d, "SARC", 4) || d[6] != 0xff || d[7] != 0xfe) return 0;
    const size_t header = rd16(d + 4), start = rd32(d + 12);
    if (header + 12 > a->n || memcmp(d + header, "SFAT", 4) || start > a->n) return 0;
    const int count = (int)rd16(d + header + 6);
    size_t names = header + 12 + (size_t)count * 16;
    if (names + 8 > a->n || memcmp(d + names, "SFNT", 4)) return 0;
    names += 8;
    a->m = calloc((size_t)count, sizeof *a->m);
    if (!a->m) return 0;
    for (int i = 0; i < count; i++) {
        const uint8_t *node = d + header + 12 + (size_t)i * 16;
        const size_t name = names + (size_t)(rd32(node + 4) & 0xffffff) * 4, lo = start + rd32(node + 8), hi = start + rd32(node + 12);
        if (name >= start || lo > hi || hi > a->n || !memchr(d + name, 0, start - name)) return 0;
        a->m[i] = (Member){(const char *)d + name, lo, hi};
    }
    a->count = count;
    return 1;
}

static const Member *member(const Archive *a, const char *dir, const char *name, const char *ext) {
    char want[128];
    snprintf(want, sizeof want, "%s/%s.%s", dir, name, ext);
    for (int i = 0; i < a->count; i++)
        if (!strcmp(a->m[i].name, want)) return &a->m[i];
    return NULL;
}

/* ---- BFLYT panes: name at +12 (24 bytes), translate x / y at +44 / +48, scale x / y at +68 / +72, size at +76 / +80 */
enum { F_X = 44, F_Y = 48, F_SX = 68, F_SY = 72, F_W = 76, F_H = 80 };

/* The section offset of the first pane of that name in the layout, 0 when there is none */
static size_t pane_at(const Archive *a, const Member *m, const char *pane) {
    static const char magics[][5] = {"pan1", "pic1", "txt1", "wnd1", "bnd1", "prt1", "ali1", "scr1"};
    const uint8_t *d = a->p;
    if (m->hi - m->lo < 0x14 || memcmp(d + m->lo, "FLYT", 4)) return 0;
    size_t pos = m->lo + rd16(d + m->lo + 6);
    const int count = (int)rd16(d + m->lo + 0x10);
    for (int i = 0; i < count && pos + 8 <= m->hi; i++) {
        const uint32_t size = rd32(d + pos + 4);
        for (size_t k = 0; k < sizeof magics / sizeof *magics; k++)
            if (!memcmp(d + pos, magics[k], 4) && pos + 84 <= m->hi && !strncmp((const char *)d + pos + 12, pane, 24) &&
                strlen(pane) < 24)
                return pos;
        if (size < 8) break;
        pos += size;
    }
    return 0;
}

/* ---- the edits: (layout, pane, field, value), with the value the game ships (the same edit at k = 1) */
typedef struct { const char *layout, *pane; int field; double value; } Edit;
typedef struct { Edit *e; int n, cap; } Edits;
static char names_pool[8192];   /* (pane names made with a number in them) */
static size_t names_used;
static const char *name_of(const char *fmt, const char *a, int i) {
    char tmp[64];
    if (a) snprintf(tmp, sizeof tmp, fmt, a, i); else snprintf(tmp, sizeof tmp, fmt, i);
    const size_t n = strlen(tmp) + 1;
    if (names_used + n > sizeof names_pool) return "";
    char *p = names_pool + names_used;
    memcpy(p, tmp, n);
    names_used += n;
    return p;
}
static void add(Edits *l, const char *layout, const char *pane, int field, double value) {
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 256;
        Edit *e = realloc(l->e, (size_t)l->cap * sizeof *e);
        if (!e) return;
        l->e = e;
    }
    l->e[l->n++] = (Edit){layout, pane, field, value};
}

/* How far the HUD's edge moves out, in a 1920-wide layout's own units (*w_hud) and in a root pane scaled by k
   (*right_hud), for a HUD spread over hud_aspect (0: the screen's) */
static void hud_extent(double k, double hud_aspect, double *w_hud, double *right_hud) {
    const double screen = SIXTEEN_NINE / k;
    if (hud_aspect <= 0 || hud_aspect >= screen * 0.99) {
        *w_hud = 960 * (1 / k - 1), *right_hud = 960 * (1 - k);
        return;
    }
    const double inner = 1 / (SIXTEEN_NINE / hud_aspect) - 1;
    *w_hud = 960 * inner, *right_hud = 960 * k * inner;
}

/* The loading screen's map: its width, the shift of its centre from x -248, and the side panel's width */
#define LOADING_MAP_MAX 1660
static void loading_map(double k, double *width, double *shift, double *panel) {
    const double w = fmin(1920 / k - 450, fmax(1470, LOADING_MAP_MAX));
    const double centre = -960 / k - 23 + w / 2;
    *width = w, *shift = centre + 248, *panel = 960 / k - (centre + w / 2 - 237);
}

static const char *const KEEP_ROOT[] = {"AppMenuBG_00", "PauseMenuBG_00", "ShopMenuParasailBG_00", "ShortCutBG_00",
                                        "TitleMenuBG_00", "EventFade_00", "EventFadeWipe_00", "CameraShutter_00",
                                        "PaAppPictureBookDetail_00", "AppMenuOverlay_00"};
/* The layouts whose markers the game places over a point in the world: their root keeps scale 1 and these panes take
   the scale instead, so the marker lands on its target */
static const char *const MARKER_ROOT[][13] = {
    {"AttentionBalloon_00", "C_Capture_00", "N_InOut_00"},
    {"AttentionLockOn_00", "N_Offset_00"},
    {"EnemyInfo_00", "Pa_EnemyLife_00", "Pa_EnemyNotice_00"},
    {"BalloonMessage_00"},
    {"Pointer_00", "N_App_00", "N_Arrow_00", "N_WeaponThrow_00"},
    {"ModorecoGauge_00", "P_Smoke_00", "P_Sh_00", "P_BaseL_00", "P_BaseR_00", "P_GlowL_00", "P_GlowR_00", "P_MainL_00",
     "P_MainR_00", "P_MainLightL_00", "P_MainLightR_00", "P_BandLightL_00", "P_BandLightR_00"},
};
static const struct { const char *pane; double x, y; } BALLOON_PART[] = {{"C_CaptureBase_00", 226.0, 20.0}, {"N_InOut_00", 30.0, -10.0}};

/* A wider picture's edits for k = 16/9 over its aspect (wide.edits) */
static void wide_edits(Edits *l, double k, double hud_aspect) {
    const double w = 960 * (1 / k - 1), wide = 1 / k;
    double w_hud, right_hud, lw, ls, lp;
    hud_extent(k, hud_aspect, &w_hud, &right_hud);
    loading_map(k, &lw, &ls, &lp);
    add(l, "AppAlbum_00", "N_FadeInOut_00", F_SX, k), add(l, "AppAlbum_00", "N_Open_01", F_SX, wide);
    for (int i = 0; i < 4; i++) add(l, "AppMap_00", name_of("N_BlurInOut_0%d", NULL, i), F_SX, wide);
    add(l, "AppMap_00", "N_MiniMap_00", F_X, -w), add(l, "AppMap_00", "N_AllMapTime_00", F_X, w);
    static const char *const map_w[] = {"N_Cut_00", "N_Capture_00", "Black8_01", "N_Cut_01", "P_MapCapture_00", "N_Cut_02",
                                        "N_IconArea_00", "W_Shadow_00"};
    for (size_t i = 0; i < sizeof map_w / sizeof *map_w; i++) add(l, "AppMap_00", map_w[i], F_W, 2250 / k);
    add(l, "AppMenuOverlay_00", "N_FadeInOut_00", F_SX, k), add(l, "AppMenuOverlay_00", "N_FadeInOut_01", F_SX, k);
    add(l, "AppMenuOverlay_00", "N_Icon_00", F_SX, k), add(l, "AppMenuOverlay_00", "N_TitleOne_01", F_SX, k);
    add(l, "AppOpenDemoWindow_00", "P_BG_00", F_SX, wide), add(l, "AutoBuilder_00", "N_BG_00", F_SX, wide);
    add(l, "CameraPointer_00", "N_InOutScope_00", F_SX, wide), add(l, "CameraPointer_00", "N_InOutScope_00", F_SY, wide);
    add(l, "CameraPointer_00", "N_Type_01", F_SX, k), add(l, "CameraPointer_00", "Pa_CameraFocus_00", F_SX, wide);
    add(l, "CameraPointer_00", "S_Scissor_00", F_SX, wide), add(l, "CameraPointer_00", "W_Shadow_01", F_SX, wide);
    add(l, "CameraSystemWindow_00", "N_AlbumCon_00", F_SX, k), add(l, "CameraSystemWindow_00", "N_InOut_00", F_SX, wide);
    add(l, "CameraSystemWindow_00", "Pa_BtnL_00", F_SX, k), add(l, "CameraSystemWindow_00", "Pa_BtnR_00", F_SX, k);
    add(l, "CameraSystemWindow_00", "T_Text_00", F_SX, k);
    add(l, "ChallengeLog_00", "C_CaptureUp_00", F_X, OFF), add(l, "ChallengeLog_00", "C_CaptureUp_01", F_X, OFF);
    add(l, "GameOver_00", "P_BG_00", F_SX, wide);
    add(l, "LoadingFade_00", "N_Logo_00", F_X, w);
    add(l, "LoadingFade_00", "N_Status_00", F_X, w), add(l, "LoadingFade_00", "N_Tips_00", F_X, -w);
    add(l, "LoadingFade_00", "P_BG_00", F_SX, wide), add(l, "LoadingFade_00", "P_BG_01", F_SX, wide);
    add(l, "LoadingFade_00", "P_Grid_00", F_SX, wide), add(l, "LoadingFade_00", "P_Bar_00", F_SX, wide);
    static const char *const cap[] = {"C_CaptureMap_00", "C_CaptureMap_01", "P_CaptureMap_00", "P_CaptureMap_01"};
    for (int i = 0; i < 4; i++) add(l, "LoadingFade_00", cap[i], F_W, lw);
    add(l, "LoadingFade_00", "N_Map_00", F_X, -248 + ls);
    add(l, "LoadingFade_00", "W_SideBGDeco_00", F_X, 960 / k), add(l, "LoadingFade_00", "W_SideBGDeco_00", F_W, lp);
    add(l, "LoadingFade_00", "P_SideBGDeco_00", F_X, 960 / k);
    add(l, "MessageLog_01", "P_Capture_00", F_SX, wide), add(l, "OwnedHorseList_00", "N_BG_00", F_SX, wide);
    add(l, "PaCommonBtnTitle_00", "B_Hit_00", F_X, OFF), add(l, "PaCommonBtnTitle_00", "N_Cursor_00", F_X, OFF);
    add(l, "PaLargeDungeonMap_00", "P_BG_00", F_SX, wide), add(l, "PaMessageBtn_00", "B_Hit_00", F_X, OFF);
    add(l, "PaRecipeCardList_00", "P_BG_00", F_SX, wide);
    add(l, "SaveLoadIcon_00", "RootPane", F_X, -right_hud);
    add(l, "ShopMenu_00", "N_BG_00", F_SX, wide), add(l, "StaffRoll_00", "N_BG_00", F_SX, wide);
    for (int i = 0; i < 2; i++)
        add(l, "PaBalloonMessage_00", BALLOON_PART[i].pane, F_SX, k), add(l, "PaBalloonMessage_00", BALLOON_PART[i].pane, F_X, BALLOON_PART[i].x * k);
    static const char *const frame[] = {"Core_00", "AlbNrm_00", "Light_00", "EdgeFast_00", "EdgeSlow_00", "EdgeFastGlow_00", "EdgeSlowGlow_00"};
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < 7; i++) {
            char t[48];
            snprintf(t, sizeof t, "P_Frame%c%s", "LR"[s], frame[i]);
            add(l, "AppMenuOverlay_00", name_of("%s", t, 0), F_SX, k);
        }
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < 2; i++) {
            char t[48];
            snprintf(t, sizeof t, "P_Frame%cDent_0%d", "LR"[s], i);
            add(l, "AppMenuOverlay_00", name_of("%s", t, 0), F_SX, k);
        }
    static const char *const framed[] = {"PauseMenuOverlay_00", "SystemLoadList_00", "SystemOption_00", "SystemSaveLoad_00"};
    for (int i = 0; i < 4; i++) {
        const char *ly = framed[i];
        add(l, ly, "P_DecoL_00", F_SX, k), add(l, ly, "P_DecoL_00", F_X, -(675 + w) * k);
        add(l, ly, "P_DecoR_00", F_SX, k), add(l, ly, "P_DecoR_00", F_X, (737 + w) * k);
        if (i == 0) {
            add(l, ly, "P_FooterBase_00", F_SX, wide), add(l, ly, "S_DecoScissor_00", F_SX, wide);
        } else {
            add(l, ly, "A_Title_00", F_SX, k), add(l, ly, "N_Header_00", F_SX, wide), add(l, ly, "N_SystemBG_00", F_SX, wide);
        }
    }
    add(l, "SystemActionGuide_00", "A_Title_00", F_SX, k), add(l, "SystemActionGuide_00", "N_Header_00", F_SX, wide);
    add(l, "SystemActionGuide_00", "N_SystemBG_00", F_SX, wide);
    add(l, "SystemActionGuide_00", "P_DecoL_01", F_SX, k), add(l, "SystemActionGuide_00", "P_DecoL_01", F_X, -(675 + w) * k);
    add(l, "SystemActionGuide_00", "P_DecoL_02", F_SX, k), add(l, "SystemActionGuide_00", "P_DecoL_02", F_X, (675 + w) * k);
    if (hud_aspect <= 0 || hud_aspect > SIXTEEN_NINE) {
        static const char *const right[] = {"EnvironmentInfo_00", "EventSkip_00", "InstantTipsAppMenu_00", "InstantTipsWithPict_00",
                                            "InstantTips_00", "NumDisplaySecond_00", "NumDisplay_00", "PickUpWin_00"};
        for (int i = 0; i < 8; i++) add(l, right[i], "RootPane", F_X, right_hud);
        add(l, "Location_00", "N_Small_00", F_X, -(388 + w_hud));
        add(l, "PlayerStatus3D_00", "N_ExtraStaminaTarget_01", F_X, -(745 + w_hud));
        add(l, "PlayerStatus_00", "N_DevilDemoTargetC_00", F_X, -(284 + w_hud));
        add(l, "PlayerStatus_00", "N_DevilDemoTargetLT_00", F_X, -(576 + w_hud));
        add(l, "PlayerStatus_00", "N_HeartGaugeTargetLT_00", F_X, -(576 + w_hud));
        add(l, "PlayerStatus_00", "N_HeartPos_00", F_X, -w_hud);
        add(l, "PlayerStatus_00", "Pa_CompanionLife_00", F_X, -(840 + w_hud));
    }
}

static const char *const SYSTEM_MENUS[] = {"SystemLoadList_00", "SystemOption_00", "SystemSaveLoad_00"};
static const char *const MAP_TALL[] = {"N_Cut_00", "N_Capture_00", "P_MapCapture_00", "Black8_01"};

/* A narrower picture's edits for k = its aspect over 16/9 (tall_edits) */
static void tall_edits(Edits *l, double k) {
    const double h = 540 * (1 / k - 1), tall = 1 / k;
    add(l, "AppAlbum_00", "N_FadeInOut_00", F_SY, k), add(l, "AppAlbum_00", "N_Open_01", F_SY, tall);
    static const char *const ov[] = {"N_FadeInOut_00", "N_FadeInOut_01", "N_Icon_00", "N_TitleOne_01"};
    for (int i = 0; i < 4; i++) add(l, "AppMenuOverlay_00", ov[i], F_SY, k);
    add(l, "CameraPointer_00", "N_Type_01", F_SY, k);
    add(l, "CameraSystemWindow_00", "N_PictureBook_00", F_SY, k), add(l, "CameraSystemWindow_00", "N_AlbumCon_00", F_SY, k);
    add(l, "CameraSystemWindow_00", "T_TextAlbum_00", F_Y, 380 + 319.5 * (tall - 1));
    add(l, "CameraSystemWindow_00", "Pa_BtnL_01", F_Y, -396 - 319.5 * (tall - 1));
    add(l, "CameraSystemWindow_00", "Pa_BtnR_01", F_Y, -396 - 319.5 * (tall - 1));
    static const char *const lf[] = {"Pa_IconPlayer_00", "Pa_LargeDungeonMap_00", "Pa_LargeDungeonMap_01", "Pa_Map_00", "Pa_Map_01"};
    for (int i = 0; i < 5; i++) add(l, "LoadingFade_00", lf[i], F_SY, k);
    for (int i = 0; i < 4; i++) add(l, "AppMap_00", name_of("N_BlurInOut_0%d", NULL, i), F_SY, tall);
    for (int i = 0; i < 4; i++) add(l, "AppMap_00", MAP_TALL[i], F_H, 1080 * tall);
    add(l, "AppMap_00", "W_Shadow_00", F_H, 1080 * tall);
    static const char *const tab[] = {"P_TabBaseSh_00", "P_TabBase_00", "P_TabBaseOverlay_00"};
    for (int i = 0; i < 3; i++) add(l, "AppMap_00", tab[i], F_H, 1080 * tall);
    static const char *const bg[] = {"AppOpenDemoWindow_00", "GameOver_00", "LoadingFade_00", "PaLargeDungeonMap_00", "PaRecipeCardList_00"};
    for (int i = 0; i < 5; i++) add(l, bg[i], "P_BG_00", F_SY, tall);
    add(l, "LoadingFade_00", "N_Base_00", F_SY, tall);
    static const char *const nbg[] = {"AutoBuilder_00", "OwnedHorseList_00", "ShopMenu_00", "StaffRoll_00"};
    for (int i = 0; i < 4; i++) add(l, nbg[i], "N_BG_00", F_SY, tall);
    static const char *const cp[] = {"N_InOutScope_00", "Pa_CameraFocus_00", "S_Scissor_00", "W_Shadow_01"};
    for (int i = 0; i < 4; i++) add(l, "CameraPointer_00", cp[i], F_SY, tall);
    add(l, "CameraSystemWindow_00", "N_InOut_00", F_SY, tall), add(l, "MessageLog_01", "P_Capture_00", F_SY, tall);
    add(l, "SystemActionGuide_00", "N_SystemBG_00", F_SY, tall);
    for (int i = 0; i < 3; i++) add(l, SYSTEM_MENUS[i], "N_SystemBG_00", F_SY, tall);
    for (int i = 0; i < 2; i++)
        add(l, "PaBalloonMessage_00", BALLOON_PART[i].pane, F_SY, k), add(l, "PaBalloonMessage_00", BALLOON_PART[i].pane, F_Y, BALLOON_PART[i].y * k);
    static const char *const top[] = {"AppAlbum_00", "AppPictureBook_00", "ChallengeLog_00", "Challenge_00", "InstantTipsWithPict_00",
                                      "InstantTips_00", "MiniGameTimer_00", "NumDisplaySecond_00", "NumDisplay_00", "PickUpWin_00",
                                      "PlayerStatus_00", "Pouch_00", "ShopMenu_00", "SystemActionGuide_00", "SystemLoadList_00",
                                      "SystemOption_00", "SystemSaveLoad_00"};
    for (size_t i = 0; i < sizeof top / sizeof *top; i++) add(l, top[i], "RootPane", F_Y, 540 * (1 - k));
    static const char *const bottom[] = {"CtrlGuide_00", "DoCommand_00", "EnvironmentInfo_00", "HorseGauge_00", "MessageDialog_00",
                                         "MessageLog_01", "PauseMenuOverlay_00", "SaveLoadIcon_00", "TreasureFullShortCut_00", "Time_00"};
    for (size_t i = 0; i < sizeof bottom / sizeof *bottom; i++) add(l, bottom[i], "RootPane", F_Y, -540 * (1 - k));
    add(l, "AppAlbum_00", "N_PicLoad_01", F_Y, -540 * (1 - k)), add(l, "AppMap_00", "N_AllMapTime_00", F_Y, -h);
    add(l, "AppMenuOverlay_00", "A_Align_00", F_Y, -(505 + h)), add(l, "AppMenuOverlay_00", "Pa_GuideLeft_00", F_Y, -(505 + h));
    add(l, "AppMenuOverlay_00", "N_TitleTab_00", F_Y, 491 + h);
    add(l, "LoadingFade_00", "N_Logo_00", F_Y, -h), add(l, "LoadingFade_00", "N_Sage_00", F_Y, -477 - 2 * h);
    add(l, "LoadingFade_00", "N_Status_00", F_Y, h), add(l, "LoadingFade_00", "N_Tips_00", F_Y, -(360 + h));
    add(l, "Location_00", "N_Large_00", F_Y, 270 + h), add(l, "Location_00", "N_Small_00", F_Y, -(395 + h));
    add(l, "MessageLog_01", "P_Capture_00", F_Y, h);
    add(l, "PaExtraStaminaGauge_00", "N_BasePattern_00", F_Y, h), add(l, "PaExtraStaminaGauge_00", "N_GaugeMainPattern_00", F_Y, h);
    add(l, "Pouch_00", "N_Info_00", F_Y, -h), add(l, "Pouch_00", "Pa_ExtraStamina_00", F_Y, -h);
    /* (these roots are moved up by k * h to the top edge: what is at the bottom edge goes down 2 * h, what fills the screen h) */
    add(l, "ShopMenu_00", "A_AlignGuide_00", F_Y, -(477 + 2 * h)), add(l, "ShopMenu_00", "N_BG_00", F_Y, -h);
    add(l, "SystemActionGuide_00", "N_SystemBG_00", F_Y, -h);
    for (int i = 0; i < 3; i++) add(l, SYSTEM_MENUS[i], "N_SystemBG_00", F_Y, -h);
    add(l, "SystemLoadList_00", "Pa_Guide_00", F_Y, -(474 + 2 * h)), add(l, "SystemOption_00", "A_Guide_00", F_Y, -(474 + 2 * h));
}

/* ---- BFLAN keys: the offsets of the keys (frame, value, slope: 12 bytes each) of the hermite curves of one pane's tag
   and target, each curve's into keys[] (at most cap in all), its key count into counts[]; the number of curves */
enum { FLPA_X = 0, FLPA_Y = 1, FLTS_SY = 4, FLPA_SIZE_X = 8, FLPA_SIZE_Y = 9 };
static int anim_keys(const Archive *a, const Member *m, const char *pane, const char *tag, int target, size_t *keys,
                     int *counts, int cap) {
    const uint8_t *d = a->p;
    if (!m || m->hi - m->lo < 0x14 || memcmp(d + m->lo, "FLAN", 4)) return -1;
    size_t pos = m->lo + rd16(d + m->lo + 6);
    int curves = 0, used = 0;
    const int sections = (int)rd16(d + m->lo + 0x10);
    for (int s = 0; s < sections && pos + 8 <= m->hi; s++) {
        const uint32_t size = rd32(d + pos + 4);
        if (!memcmp(d + pos, "pai1", 4)) {
            const size_t table = pos + rd32(d + pos + 16);
            const int entries = (int)rd16(d + pos + 14);
            for (int e = 0; e < entries; e++) {
                const size_t eo = pos + rd32(d + table + 4 * (size_t)e);
                if (eo + 32 > m->hi || strncmp((const char *)d + eo, pane, 28)) continue;
                for (int t = 0; t < d[eo + 28]; t++) {
                    const size_t to = eo + rd32(d + eo + 32 + 4 * (size_t)t);
                    if (to + 8 > m->hi || memcmp(d + to, tag, 4)) continue;
                    for (int g = 0; g < d[to + 4]; g++) {
                        const size_t go = to + rd32(d + to + 8 + 4 * (size_t)g);
                        if (go + 12 > m->hi || d[go + 1] != target) continue;
                        if (d[go + 2] != 2) return -1;   /* (not hermite) */
                        const size_t k0 = go + rd32(d + go + 8);
                        const int n = (int)rd16(d + go + 4);
                        if (curves >= 16 || used + n > cap || k0 + 12 * (size_t)n > m->hi) return -1;
                        for (int i = 0; i < n; i++) keys[used + i] = k0 + 12 * (size_t)i;
                        counts[curves++] = n;
                        used += n;
                    }
                }
            }
        }
        if (size < 8) break;
        pos += size;
    }
    return curves;
}

typedef struct { int written, skipped; char first[6][120]; } Report;
static void skip(Report *r, const char *fmt, const char *a, const char *b, double x, double y) {
    if (r->skipped < 6) snprintf(r->first[r->skipped], sizeof r->first[0], fmt, a, b, x, y);
    r->skipped++;
}

/* The animation keys of a wider picture (anim_edits, wide_anim, loading_anim) */
static void wide_anims(Archive *a, double k, double hud_aspect, Report *r) {
    double w_hud, right_hud, lw, shift, lp;
    hud_extent(k, hud_aspect, &w_hud, &right_hud);
    loading_map(k, &lw, &shift, &lp);
    uint8_t *d = a->p;
    /* (fixed offsets in the shipped keys: the dragon's tears icon zooms 1.08 and 1.28, and the minimap's slide-in ends
       at x 765, the right edge of a 16:9 layout) */
    struct { const char *anim; int off; double shipped, value; } fixed[10];
    int nf = 0;
    fixed[nf++] = (__typeof__(fixed[0])){"PaMapIconDragonTears_00_Zoom", 288, 1.08, 1.08 / k};
    fixed[nf++] = (__typeof__(fixed[0])){"PaMapIconDragonTears_00_Zoom", 300, 1.28, 1.28 / k};
    if (hud_aspect <= 0 || hud_aspect > SIXTEEN_NINE) {
        static const int offs[] = {872, 880, 1628, 1636, 3264, 3272, 3468, 3476};
        for (int i = 0; i < 8; i++) fixed[nf++] = (__typeof__(fixed[0])){"AppMap_00_MiniMap", offs[i], 765.0, 765 + w_hud};
    }
    for (int i = 0; i < nf; i++) {
        const Member *m = member(a, "anim", fixed[i].anim, "bflan");
        if (!m || m->lo + fixed[i].off + 4 > m->hi || fabs(rdf(d + m->lo + fixed[i].off) - fixed[i].shipped) >= 1e-4) {
            skip(r, "%s +%s: not the shipped key", fixed[i].anim, "", 0, 0);
            continue;
        }
        wrf(d + m->lo + fixed[i].off, (float)fixed[i].value), r->written++;
    }
    /* the full map's width keys: 2250 becomes 2250 / k */
    static const char *const sized[] = {"N_IconArea_00", "N_Cut_00", "N_Capture_00", "P_MapCapture_00", "Black8_01", "N_Cut_01", "N_Cut_02"};
    const Member *mini = member(a, "anim", "AppMap_00_MiniMap", "bflan");
    for (int p = 0; p < 7; p++) {
        size_t keys[64];
        int counts[16];
        const int c = anim_keys(a, mini, sized[p], "FLPA", FLPA_SIZE_X, keys, counts, 64);
        int total = 0, found = 0;
        for (int i = 0; i < c; i++) total += counts[i];
        for (int i = 0; i < total; i++)
            if (fabs(rdf(d + keys[i] + 4) - 2250) < 1e-3) wrf(d + keys[i] + 4, (float)(2250 / k)), found++;
        if (found) r->written++; else skip(r, "AppMap_00_MiniMap %s: no width key of %s", sized[p], "2250", 0, 0);
    }
    /* the loading screen's map slides by 24 units in its bar's animations: the keys move with the map's centre */
    static const struct { const char *anim; double a, b; } slide[] = {{"LoadingFade_00_BarIn", -278, -302}, {"LoadingFade_00_BarOut", -302, -326}};
    for (int s = 0; s < 2; s++) {
        size_t keys[16];
        int counts[16];
        const int c = anim_keys(a, member(a, "anim", slide[s].anim, "bflan"), "N_Map_00", "FLPA", FLPA_X, keys, counts, 16);
        int total = 0;
        for (int i = 0; i < c; i++) total += counts[i];
        if (total != 2 || fabs(rdf(d + keys[0] + 4) - slide[s].a) > 1e-3 || fabs(rdf(d + keys[1] + 4) - slide[s].b) > 1e-3) {
            skip(r, "%s N_Map_00 x: not the shipped keys%s", slide[s].anim, "", 0, 0);
            continue;
        }
        for (int i = 0; i < 2; i++) wrf(d + keys[i] + 4, rdf(d + keys[i] + 4) + (float)shift);
        r->written++;
    }
}

/* The animation keys of a narrower picture (tall_anim) */
static void tall_anims(Archive *a, double k, Report *r) {
    const double h = 540 * (1 / k - 1);
    uint8_t *d = a->p;
    size_t keys[64];
    int counts[16];
    const Member *mini = member(a, "anim", "AppMap_00_MiniMap", "bflan");
    /* the minimap's four cut panes slide in on lines from y 0 to -360, the bottom of a 16:9 layout */
    for (int p = 0; p < 4; p++) {
        char pane[16];
        snprintf(pane, sizeof pane, "N_Cut_0%d", p);
        const int c = anim_keys(a, mini, pane, "FLPA", FLPA_Y, keys, counts, 64);
        if (c != 1 || counts[0] != 2) { skip(r, "AppMap_00_MiniMap %s: %s y curves", pane, "not one", 0, 0); continue; }
        const size_t k0 = keys[0], k1 = keys[1];
        if (!(rdf(d + k0) == 0 && rdf(d + k0 + 4) == 0 && fabs(rdf(d + k0 + 8) + 360) < 1e-3 && rdf(d + k1) == 1 &&
              fabs(rdf(d + k1 + 4) + 360) < 1e-3 && rdf(d + k1 + 8) == 0)) {
            skip(r, "AppMap_00_MiniMap %s: %s", pane, "not a line from 0 to y -360", 0, 0);
            continue;
        }
        wrf(d + k0 + 8, (float)-(360 + h)), wrf(d + k1 + 4, (float)-(360 + h)), r->written++;
    }
    for (int p = 0; p < 4; p++) {
        const int c = anim_keys(a, mini, MAP_TALL[p], "FLPA", FLPA_SIZE_Y, keys, counts, 64);
        int total = 0, found = 0;
        for (int i = 0; i < c; i++) total += counts[i];
        for (int i = 0; i < total; i++)
            if (fabs(rdf(d + keys[i] + 4) - 1080) < 1e-3) wrf(d + keys[i] + 4, (float)(1080 / k)), found++;
        if (found) r->written++; else skip(r, "AppMap_00_MiniMap %s: no height key of %s", MAP_TALL[p], "1080", 0, 0);
    }
    {   /* the large place name of a discovery: its height keys 285, 285, 260 move to the top edge */
        const int c = anim_keys(a, member(a, "anim", "Location_00_IsDiscovery", "bflan"), "N_Large_00", "FLPA", FLPA_Y, keys, counts, 64);
        if (c == 1 && counts[0] == 3 && rdf(d + keys[0] + 4) == 285 && rdf(d + keys[1] + 4) == 285 && rdf(d + keys[2] + 4) == 260) {
            for (int i = 0; i < 3; i++) wrf(d + keys[i] + 4, rdf(d + keys[i] + 4) + (float)h);
            r->written++;
        } else skip(r, "Location_00_IsDiscovery N_Large_00: %s%s", "not the shipped keys", "", 0, 0);
    }
    {   /* the dragon's tears map icon zooms 1.08 and 1.28: on the stretched axis by 1 / k more */
        const int c = anim_keys(a, member(a, "anim", "PaMapIconDragonTears_00_Zoom", "bflan"), "P_Geoglyph_00", "FLTS", FLTS_SY, keys, counts, 64);
        if (c == 1 && counts[0] == 2 && fabs(rdf(d + keys[0] + 4) - 1.08) < 1e-4 && fabs(rdf(d + keys[1] + 4) - 1.28) < 1e-4) {
            for (int i = 0; i < 2; i++) wrf(d + keys[i] + 4, rdf(d + keys[i] + 4) / (float)k);
            r->written++;
        } else skip(r, "PaMapIconDragonTears_00_Zoom P_Geoglyph_00: %s%s", "not the shipped keys", "", 0, 0);
    }
}

static int listed(const char *const *list, size_t n, const char *name) {
    for (size_t i = 0; i < n; i++) if (!strcmp(list[i], name)) return 1;
    return 0;
}

/* The archive edited in place for a picture of ratio r (not 16:9); hud_aspect as hud_extent's */
static void apply(Archive *a, double r, double hud_aspect, Report *rep) {
    const int wide = r > SIXTEEN_NINE;
    const double k = wide ? SIXTEEN_NINE / r : r / SIXTEEN_NINE;
    const int root_field = wide ? F_SX : F_SY;
    uint8_t *d = a->p;
    /* every layout's root scaled back to 16:9, but the full-screen ones' and the markers' */
    for (int i = 0; i < a->count; i++) {
        const char *n = a->m[i].name;
        const size_t len = strlen(n);
        if (strncmp(n, "blyt/", 5) || len < 12 || strcmp(n + len - 6, ".bflyt")) continue;
        char layout[96];
        snprintf(layout, sizeof layout, "%.*s", (int)(len - 11), n + 5);
        if (listed(KEEP_ROOT, sizeof KEEP_ROOT / sizeof *KEEP_ROOT, layout)) continue;
        const char *const *marker = NULL;
        for (size_t mk = 0; mk < sizeof MARKER_ROOT / sizeof *MARKER_ROOT; mk++)
            if (!strcmp(MARKER_ROOT[mk][0], layout)) marker = MARKER_ROOT[mk];
        if (marker) {
            size_t at[13];
            int ok = 1, np = 0;
            for (int p = 0; p < 13 && (p == 0 || marker[p]); p++) {
                const char *pane = p == 0 ? "RootPane" : marker[p];
                const size_t s = pane_at(a, &a->m[i], pane);
                if (!s || fabs(fabsf(rdf(d + s + root_field)) - 1.0) > 1e-3) { ok = 0; skip(rep, "%s %s: no pane or not scale 1", layout, pane, 0, 0); break; }
                at[np++] = s + root_field;
            }
            if (ok) {
                for (int p = 1; p < np; p++) wrf(d + at[p], (float)(k * rdf(d + at[p])));
                rep->written++;
            }
            continue;
        }
        const size_t s = pane_at(a, &a->m[i], "RootPane");
        if (!s || fabs(rdf(d + s + root_field) - 1.0) > 1e-3) { skip(rep, "%s %s: no root pane of scale 1", layout, "RootPane", 0, 0); continue; }
        wrf(d + s + root_field, (float)k), rep->written++;
    }
    /* the edits, each checked against its value at k = 1, the game's */
    Edits now = {0}, shipped = {0};
    names_used = 0;
    if (wide) wide_edits(&now, k, hud_aspect), wide_edits(&shipped, 1.0, hud_aspect);
    else tall_edits(&now, k), tall_edits(&shipped, 1.0);
    for (int i = 0; i < now.n && i < shipped.n; i++) {
        const Edit *e = &now.e[i];
        const Member *m = member(a, "blyt", e->layout, "bflyt");
        const size_t s = m ? pane_at(a, m, e->pane) : 0;
        if (!s) { skip(rep, "%s %s: no such pane", e->layout, e->pane, 0, 0); continue; }
        const float have = rdf(d + s + e->field);
        if (e->value != OFF && fabs(have - shipped.e[i].value) > 1e-3) {
            skip(rep, "%s %s: %g, not %g", e->layout, e->pane, have, shipped.e[i].value);
            continue;
        }
        wrf(d + s + e->field, (float)e->value), rep->written++;
    }
    free(now.e), free(shipped.e);
    if (wide) wide_anims(a, k, hud_aspect, rep); else tall_anims(a, k, rep);
}

/* The game folder, with its separator */
static int game_dir(char *out, size_t cap) {
    char path[MAX_PATH];
    const DWORD len = hos_game_path_a(path, MAX_PATH);
    char *slash = len ? (strrchr(path, 92) ? strrchr(path, 92) : strrchr(path, 47)) : NULL;
    if (!slash) return 0;
    slash[1] = 0;
    return snprintf(out, cap, "%s", path) < (int)cap;
}

/* The HUD's width on a wider picture: 0 the screen's (full), else 21/9 or 16/9 */
static double hud_aspect_setting(void) {
    const char *e = getenv("HOS_TOTK_HUD_WIDTH");
    if (!e || !*e || !strcmp(e, "full")) return 0;
    if (!strcmp(e, "21:9")) return 21.0 / 9.0;
    if (!strcmp(e, "16:9")) return SIXTEEN_NINE;
    return 0;
}

/* (host/nn_fs.c OpenFile) The file to read in place of the game's `guest` path: TotK's UI layout archive rewritten for
   the picture's shape. 1 with *out; 0 the game's own */
int hos_ultrawide_redirect(const char *guest, char *out, size_t cap) {
    if (!hos_game_is_totk()) return 0;
    const char *rel = strstr(guest, ":/");
    if (!rel) return 0;
    rel += 2;
    int hos_totk_heapdef_redirect(const char *rel, char *out, size_t cap);   /* (host/totk_heap.c: the HeapDef grown) */
    if (hos_totk_heapdef_redirect(rel, out, cap)) return 1;
    int hos_totk_distance_redirect(const char *rel, char *out, size_t cap);   /* (host/totk_distance.c: the actor table's radii) */
    if (hos_totk_distance_redirect(rel, out, cap)) return 1;
    if (_strnicmp(rel, "UI/LayoutArchive/Common.Product.", 32)) return 0;
    const size_t rn = strlen(rel);
    if (rn < 41 || _stricmp(rel + rn - 9, ".blarc.zs")) return 0;
    const float ratio = hos_totk_picture_ratio();
    if (!hos_totk_display_on() || ratio <= 0 || !env_on_or("HOS_TOTK_LAYOUT", 1)) {   /* (the game's shape, or its layouts asked) */
        static volatile LONG told;
        if (hos_totk_display_on() && ratio > 0 && !InterlockedExchange(&told, 1))
            hos_log("totk: layout: the game's own HUD and menus (HOS_TOTK_LAYOUT=0), stretched to the %.4f picture", ratio);
        return hos_totk_prompts_common(rel, out, cap);
    }
    static volatile LONG state;   /* 0 not made, 1 being made, 2 made, 3 none */
    static char of[MAX_PATH], path[MAX_PATH];
    if (InterlockedCompareExchange(&state, 1, 0) == 0) {
        LONG result = 3;
        snprintf(of, sizeof of, "%s", rel);
        size_t n = 0;
        Archive a = {0};
        a.p = hos_zs_read_romfs(rel, &n, 256u << 20);
        a.n = n;
        if (!a.p || !sarc_open(&a)) {
            hos_log("totk: layout: %s could not be read as a SARC archive: the game's own HUD and menus", rel);
        } else {
            Report rep = {0};
            const double hud = hud_aspect_setting();
            apply(&a, ratio, hud, &rep);
            hos_totk_prompts_common_put(rel, a.p, a.n);
            uint32_t pw, ph;
            hos_totk_picture_size(&pw, &ph);
            char dir[MAX_PATH];
            const char *base = strrchr(rel, '/') + 1;
            if (game_dir(dir, sizeof dir)) {
                char sub[MAX_PATH];
                snprintf(sub, sizeof sub, "%scache", dir), CreateDirectoryA(sub, NULL);
                snprintf(sub, sizeof sub, "%scache/totk-layout", dir), CreateDirectoryA(sub, NULL);
                snprintf(sub, sizeof sub, "%scache/totk-layout/%ux%u%s", dir, pw, ph, hud > 0 ? (hud > 2 ? "-hud21x9" : "-hud16x9") : "");
                CreateDirectoryA(sub, NULL);
                snprintf(path, sizeof path, "%s/%s", sub, base);
                if (hos_zs_write(path, a.p, a.n)) result = 2;
            }
            hos_log("totk: layout: %s for the %ux%u picture: %d edits written, %d left as the game has them%s", rel, pw, ph,
                    rep.written, rep.skipped, result == 2 ? "" : " (the file could not be written: the game's own)");
            for (int i = 0; i < rep.skipped && i < 6; i++) hos_log("totk: layout: left: %s", rep.first[i]);
        }
        free(a.m), free(a.p);
        InterlockedExchange(&state, result);
    }
    while (state == 1) Sleep(1);
    if (state != 2 || _stricmp(of, rel)) return hos_totk_prompts_common(rel, out, cap);
    snprintf(out, cap, "%s", path);
    return 1;
}
