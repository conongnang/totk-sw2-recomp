/* (totk) The mouse in TotK's own menus: the title, the save and load lists, the inventory, the System tab, Options,
   shops, dialogue choices, dialogs. While one of their screens has the game's focus box (eui's BoxCursor, the frame the
   D-pad moves), Windows' pointer is let go from the mouse camera and shown (host/display.c's game menu mouse, as it was
   there for Ocarina of Time's menus), the entry under it takes the focus as if the D-pad had moved there (the game's own
   highlight, sound and description), a left click is A on that entry, a right click B, a middle click Y (which is
   the left button's in play), and the wheel steps the focus.
   Nothing is drawn and no game code is called: at each pad read (host/nn_hid.c read_input, on the thread that reads the
   pad) the open screens are read from guest memory and the focus is moved with the three writes
   eui::BoxCursorMgr::moveBoxCursor makes, which the game's BoxCursorControl takes, checks and draws at its next update.

   On the map, which has no focus box, the captured mouse moves the map's cursor (the left stick), left click is A, right
   click B, and the wheel zooms (the right stick). In a dialogue box a click does that only with the row "Mouse clicks in
   dialogue" on (left B, right A). A D-pad quick strip steps with the wheel, the Purah Pad's camera zooms with it. The
   ability wheel needs nothing here: with L held the mouse already points on the right stick.

   Adapted from TotK Recomp's runtime/menu_cursor.c and the wheel and clicks of its runtime/input.c @ dec303ba
   (github.com/valentderah/totk-pc-recomp), Copyright (c) 2026 Valiantsin Dzerakh, MIT, the former itself adapted from
   Weeping of the Empire's engine/runtime/totk_menu_cursor.cpp @ df0586cd (github.com/daniel-madrid-07/weeping-of-the-empire),
   Copyright (c) 2026 daniel-madrid-07, MIT. Their permission notice:

     Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
     documentation files (the "Software"), to deal in the Software without restriction, including without limitation
     the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
     permit persons to whom the Software is furnished to do so, subject to the following conditions:

     The above copyright notice and this permission notice shall be included in all copies or substantial portions of
     the Software.

     THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
     THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
     AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
     TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
     SOFTWARE.

   The offsets are those the Switch 2 main 6fc84352's own code uses, each read there (docs/totk/branch-menumouse.md has
   the functions); `expect` below holds the words that prove the ones written to, and any other code leaves all this off.
   Every guest pointer is checked before it is read, and a screen that is not as expected has no pointer: the keys and
   the pad work as without this file. HOS_TOTK_MENU_LOG=1 logs the open screens, their entries' boxes and the focus,
   HOS_TOTK_MENU_PANES=1 every pane they show, with its name. */
#include "hos.h"
#include "game_settings.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "totk_menu.h"
#include "../gpu/vk/vk_api.h"   /* (HOS_MOUSE_LEFT, HOS_MOUSE_RIGHT) */
#ifndef LONGSHOT_ENV_H   /* (env_on: the switches' one rule) */
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* ---- the game's objects (Switch 2 main 6fc84352, guest addresses and offsets) ---- */
#define SCREEN_MGR 0x83c3a8a0ull    /* eui::ScreenMgr::sInstance */
#define MOVE_BOX_CURSOR 0x829f555cull   /* eui::BoxCursorMgr::moveBoxCursor(node), a method of the manager's vtable */
/* eui::ScreenMgr: the screens' array (count, pointers), the BoxCursorMgr */
enum { SM_COUNT = 0x8, SM_SCREENS = 0x10, SM_BOX_MGR = 0x3f8, SM_SIZE = 0x450 };
/* eui::BoxCursorMgr: its ScreenMgr, a BoxCursorControl for each draw target. BoxCursorControl: the node the box is at,
   the node it is asked to go to */
enum { BM_SCREEN_MGR = 0x8, BM_CONTROLS = 0x28, CTL_ACTIVE = 0x58, CTL_RESERVED = 0x60, CTL_SIZE = 0x80 };
/* eui::Screen */
enum { SCR_MGR = 0x20, SCR_LAYOUT = 0x28, SCR_DRAW_INFO = 0x60, SCR_NODES = 0x80, SCR_NODE_LINK = 0x94, SCR_RESERVED = 0x150,
       SCR_STATE = 0x16e, SCR_REQUEST = 0x175, SCR_SIZE = 0x178, SCR_OPEN = 2 };
/* eui::BoxCursorNode, eui::AnimButton (its flags: BTN_USABLE, both bits, is active and enabled) */
enum { NODE_BUTTON = 0x18, NODE_SCREEN = 0x20, NODE_SIZE = 0x28 };
enum { BTN_LAYOUT = 0x20, BTN_FLAGS = 0x40, BTN_HIT_PANE = 0x58, BTN_SIZE = 0x68, BTN_USABLE = 0x20010 };
/* nn::ui2d::DrawInfo: projection (4 x 4) and view (3 x 4); nn::ui2d::Layout: root pane, size, name */
enum { DI_PROJ = 0x10, DI_VIEW = 0x50, LYT_ROOT = 0x18, LYT_SIZE = 0x28, LYT_NAME = 0x30 };
/* nn::ui2d::Pane */
enum { PANE_LINK = 0x8, PANE_PARENT = 0x18, PANE_CHILDREN = 0x20, PANE_EXTENT = 0x50, PANE_FLAG = 0x58, PANE_ALPHA = 0x59,
       PANE_BASE = 0x5b, PANE_MTX = 0x70, PANE_SIZE = 0xa0, PANE_NAME = 0xb0, PANE_NAME_MAX = 24 };

/* The words of the game's code this was written for: the instance's address and the size of the object, where
   ScreenMgr keeps the BoxCursorMgr and that one its ScreenMgr, the three writes of moveBoxCursor, the control taking the
   node asked for, and the node's own test (its screen, the screen's state) */
static const struct { uint64_t at; uint32_t n, w[8]; } expect[] = {
    {0x80d07f18, 2, {0xf0017996, 0xf94452d3}},             /* adrp x22; ldr x19,[x22,#0x8a0] */
    {0x80d0872c, 3, {0xf901fe88, 0xb4000048, 0xf9000514}}, /* str x8,[x20,#0x3f8]; cbz; str x20,[x8,#8] */
    {MOVE_BOX_CURSOR + 0x54, 8, {0xf9003101, 0xf940a928, 0xeb01011f, 0x540000a0, 0x3945d528, 0xf900a921, 0x321e0108,
                                 0x3905d528}},              /* str x1,[x8,#0x60]; [x9,#0x150]; [x9,#0x175] |= 4 */
    {0x809953b0, 2, {0xf9403276, 0xf900327f}},             /* ldr x22,[x19,#0x60]; str xzr,[x19,#0x60] */
    {0x809952d0, 2, {0xf9402e74, 0xf9002e76}},             /* ldr x20,[x19,#0x58]; str x22,[x19,#0x58] */
    {0x80994b90, 4, {0xf9401009, 0x2a1f03e8, 0x3945b92a, 0x7100095f}},   /* ldr x9,[x0,#0x20]; ldrb w10,[x9,#0x16e]; cmp #2 */
};

enum { IN_IMAGE = 1 };   /* (hos_mem_region's class of the image: a vtable is there) */
#define MAX_NODES 512
#define MAX_SCREENS 1024
#define BIT_A 1ull
#define BIT_B 2ull
#define BIT_Y 8ull
#define BIT_L (1ull << 6)
#define BIT_R (1ull << 7)
#define BIT_UP (1ull << 13)
#define BIT_DOWN (1ull << 15)
#define MS 1000000LL
#define SCAN_NS (50 * MS)        /* the open screens are read this often: each costs a few checks of its memory */
#define GAP_NS (300 * MS)        /* a menu's focus gap (a tab turned, a dialog opening): the pointer stays */
#define TALK_GAP_NS (500 * MS)   /* the dialogue box closed between two lines: a click is still the dialogue's */
#define ASK_NS (300 * MS)        /* a click waits this long for the focus it asked for */
#define TURN_NS (700 * MS)       /* a tab turned by a click: a press that turned none in this time is made once more */
#define HOLD_NS (80 * MS)        /* a click's button: held this long and over HOLD_FRAMES presents, HOLD_MAX_NS at most, */
#define HOLD_FRAMES 3            /* so the game sees one press whatever its frame rate */
#define HOLD_MAX_NS (400 * MS)
#define DEAD_ZONE 6.0f           /* layout units (1920 across): how far the pointer moves before it takes back a focus the
                                    wheel or the keys moved away from it */

static int ok_at(uint64_t a, uint64_t n) { return a >= 0x10000 && !(a & 7) && hos_mem_region(a, n); }
static uint8_t rd8(uint64_t a) { return __atomic_load_n((const uint8_t *)GP(a), __ATOMIC_RELAXED); }
static uint32_t rd32(uint64_t a) { uint32_t v; memcpy(&v, GP(a), 4); return v; }
static uint64_t rd64(uint64_t a) { uint64_t v; memcpy(&v, GP(a), 8); return v; }
static float rdf(uint64_t a) { float v; memcpy(&v, GP(a), 4); return v; }
/* An object of the game with a vtable: mapped, the vtable in the image */
static int object(uint64_t a, uint64_t n) { return ok_at(a, n) && hos_mem_region(rd64(a), 8) == IN_IMAGE; }

static int proven(void) {
    static int ok = -1;
    if (ok >= 0) return ok;
    int good = hos_game_is_totk();
    for (size_t i = 0; good && i < sizeof expect / sizeof *expect; i++) {
        good = hos_mem_region(expect[i].at, 4ull * expect[i].n) != 0;
        for (uint32_t k = 0; good && k < expect[i].n; k++) good = rd32(expect[i].at + 4ull * k) == expect[i].w[k];
    }
    if (hos_game_is_totk())
        hos_log("menu mouse: %s", good ? "ready for the game's menus"
                                       : "the game's menu code is not the one expected: the mouse stays out of its menus");
    return ok = good;
}

/* ---- panes: eui::AnimButton::HitTest's rules ---- */
static int pane_shown(uint64_t pane) {
    if (!object(pane, PANE_SIZE) || !(rd8(pane + PANE_FLAG) & 1) || !rd8(pane + PANE_ALPHA)) return 0;
    int depth = 0;
    for (uint64_t p = rd64(pane + PANE_PARENT); p; p = rd64(p + PANE_PARENT)) {
        if (++depth > 64 || !ok_at(p, PANE_MTX)) return 0;
        const uint8_t f = rd8(p + PANE_FLAG);
        if (!(f & 1) || ((f & 2) && !rd8(p + PANE_ALPHA))) return 0;
    }
    return 1;
}
typedef struct { float cx, cy, hw, hh; } Box;   /* (layout units, the origin at the centre, y up: centre and half size) */
static int pane_box(uint64_t pane, Box *b) {
    const float w = rdf(pane + PANE_EXTENT), h = rdf(pane + PANE_EXTENT + 4);
    const float m00 = rdf(pane + PANE_MTX), m11 = rdf(pane + PANE_MTX + 0x14);
    const uint8_t base = rd8(pane + PANE_BASE), bh = base & 3, bv = base >> 2 & 3;
    b->hw = fabsf(w * m00) * 0.5f, b->hh = fabsf(h * m11) * 0.5f;
    b->cx = rdf(pane + PANE_MTX + 0xc), b->cy = rdf(pane + PANE_MTX + 0x1c);
    if (bh == 1) b->cx += b->hw; else if (bh == 2) b->cx -= b->hw;   /* (the translation is the left or right edge) */
    if (bv == 1) b->cy -= b->hh; else if (bv == 2) b->cy += b->hh;   /* (the top or bottom edge) */
    return isfinite(b->cx) && isfinite(b->cy) && isfinite(b->hw) && isfinite(b->hh);
}

/* ---- a screen's way to the picture: layout units to -1..1, right and up ---- */
typedef struct { int scaled; float w, h, sx, sy, ox, oy; } Way;   /* (n = o + s * layout; scaled: by the draw transform) */
/* (at most the picture's own transform: one with a turn in it, or no numbers, is not used) */
static Way way_of(uint64_t scr) {
    Way t = {0, 1920, 1080, 0, 0, 0, 0};
    const uint64_t lyt = rd64(scr + SCR_LAYOUT), di = rd64(scr + SCR_DRAW_INFO);
    if (ok_at(lyt, LYT_SIZE + 8)) {
        const float w = rdf(lyt + LYT_SIZE), h = rdf(lyt + LYT_SIZE + 4);
        if (w >= 64 && w <= 16384 && h >= 64 && h <= 16384) t.w = w, t.h = h;
    }
    t.sx = 2 / t.w, t.sy = 2 / t.h;
    if (!ok_at(di, DI_VIEW + 48)) return t;
    float p[16], v[12];
    memcpy(p, GP(di + DI_PROJ), sizeof p);
    memcpy(v, GP(di + DI_VIEW), sizeof v);
    for (int i = 0; i < 16; i++) if (!isfinite(p[i])) return t;
    for (int i = 0; i < 12; i++) if (!isfinite(v[i])) return t;
    if (fabsf(p[1]) > 1e-5f || fabsf(p[4]) > 1e-5f || fabsf(v[1]) > 1e-4f || fabsf(v[4]) > 1e-4f ||
        fabsf(p[12]) > 1e-6f || fabsf(p[13]) > 1e-6f || fabsf(p[14] * v[8]) > 1e-6f || fabsf(p[14] * v[9]) > 1e-6f)
        return t;
    const float cw = p[14] * v[11] + p[15];
    if (!(fabsf(cw) > 1e-6f)) return t;
    const float sx = p[0] * v[0] / cw, ox = (p[0] * v[3] + p[2] * v[11] + p[3]) / cw;
    float sy = p[5] * v[5] / cw, oy = (p[5] * v[7] + p[6] * v[11] + p[7]) / cw;
    if (sy < 0) sy = -sy, oy = -oy;   /* (a projection with y down: the picture is the same) */
    if (!(sx > 0) || !(sy > 0) || !isfinite(ox) || !isfinite(oy)) return t;
    if (fabsf(ox) < 0.01f && fabsf(oy) < 0.01f && fabsf(sx * t.w / 2 - 1) < 0.01f && fabsf(sy * t.h / 2 - 1) < 0.01f) return t;
    t.scaled = 1, t.sx = sx, t.sy = sy, t.ox = ox, t.oy = oy;
    return t;
}
static int box_has(const Box *b, const Way *t, float nx, float ny) {
    return fabsf(nx - (t->ox + t->sx * b->cx)) <= t->sx * b->hw && fabsf(ny - (t->oy + t->sy * b->cy)) <= t->sy * b->hh;
}

/* ---- screens, nodes, the focus ---- */
typedef struct { uint64_t mgr, control, node, screen; } Focus;
static int is_open(uint64_t scr, uint64_t mgr) {
    return object(scr, SCR_SIZE) && rd64(scr + SCR_MGR) == mgr && rd8(scr + SCR_STATE) == SCR_OPEN;
}
static uint64_t screen_mgr(void) {
    if (!proven() || !ok_at(SCREEN_MGR, 8)) return 0;
    const uint64_t sm = rd64(SCREEN_MGR);
    return ok_at(sm, SM_SIZE) ? sm : 0;
}
/* The BoxCursorMgr of this ScreenMgr, only when it is one: it names its ScreenMgr, and moveBoxCursor is a method of it */
static uint64_t box_mgr(uint64_t sm) {
    const uint64_t bm = sm ? rd64(sm + SM_BOX_MGR) : 0;
    if (!object(bm, BM_CONTROLS + 16) || rd64(bm + BM_SCREEN_MGR) != sm) return 0;
    const uint64_t vt = rd64(bm);
    if (hos_mem_region(vt, 64) != IN_IMAGE) return 0;
    for (int i = 0; i < 8; i++)
        if (rd64(vt + 8ull * (uint64_t)i) == MOVE_BOX_CURSOR) return bm;
    return 0;
}
static int node_ok(uint64_t node, uint64_t scr) {
    return object(node, NODE_SIZE) && rd64(node + NODE_SCREEN) == scr;
}
/* Where the focus box is: a node of an open screen; all 0 in play */
static Focus focus_now(void) {
    const Focus none = {0};
    const uint64_t sm = screen_mgr(), bm = box_mgr(sm);
    for (int i = 0; bm && i < 2; i++) {
        const uint64_t ctl = rd64(bm + BM_CONTROLS + 8ull * (uint64_t)i);
        if (!object(ctl, CTL_SIZE)) continue;
        const uint64_t node = rd64(ctl + CTL_ACTIVE);
        if (!ok_at(node, NODE_SIZE)) continue;
        const uint64_t scr = rd64(node + NODE_SCREEN);
        if (is_open(scr, sm) && node_ok(node, scr)) return (Focus){sm, ctl, node, scr};
    }
    return none;
}
static void layout_name(uint64_t lyt, char *out, size_t n) {
    snprintf(out, n, "?");
    const uint64_t name = ok_at(lyt, LYT_NAME + 8) ? rd64(lyt + LYT_NAME) : 0;
    if (name < 0x10000 || !hos_mem_region(name, n)) return;
    memcpy(out, GP(name), n - 1);
    out[n - 1] = 0;
    for (char *q = out; *q; q++) if (*q < 0x20 || *q > 0x7e) { *q = 0; break; }
}
/* The screen's nodes: a list whose head {prev, next} is in the screen and whose links lie at a fixed place in each node.
   A list that does not hold together gives none */
static uint64_t nodes[MAX_NODES], buttons_of[MAX_NODES];   /* (menu_lock) */
static int nodes_of(uint64_t scr) {
    const uint64_t head = scr + SCR_NODES;
    const int32_t off = (int32_t)rd32(scr + SCR_NODE_LINK);
    int n = 0, links = 0;
    if (off < 0 || off > 0x100 || (off & 7)) return 0;
    uint64_t before = head;
    for (uint64_t link = rd64(head + 8); link != head; link = rd64(link + 8)) {
        if (!ok_at(link, 16) || rd64(link) != before) return 0;
        const uint64_t node = link - (uint64_t)off;
        if (!node_ok(node, scr)) return 0;
        before = link;
        const uint64_t button = rd64(node + NODE_BUTTON);   /* (a node may have none: nothing to point at) */
        if (object(button, BTN_SIZE)) nodes[n] = node, buttons_of[n] = button, n++;
        if (++links >= MAX_NODES) return 0;
    }
    return n;
}
static int usable(uint64_t btn) { return !(~rd32(btn + BTN_FLAGS) & BTN_USABLE); }
static uint64_t root_pane(uint64_t btn) {
    const uint64_t lyt = rd64(btn + BTN_LAYOUT);
    return ok_at(lyt, LYT_ROOT + 8) ? rd64(lyt + LYT_ROOT) : 0;
}
/* Every usable button's shown hit pane lies off the picture: they are stale (TotK has no touch; the dialogue choices' are
   far from where the choices are drawn), and the buttons' own layouts stand for them */
static int hit_panes_stale(int n, const Way *t) {
    int seen = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t pane = rd64(buttons_of[i] + BTN_HIT_PANE);
        Box b;
        if (!usable(buttons_of[i]) || !pane_shown(pane) || !pane_box(pane, &b)) continue;
        seen++;
        if (fabsf(t->ox + t->sx * b.cx) <= 1 && fabsf(t->oy + t->sy * b.cy) <= 1) return 0;
    }
    return seen > 0;
}
/* how far to its left an entry of this screen reaches, in its own widths: an option's name stands beside its hit pane, which
   is its value alone (the row is 240 to 1152 of the picture's 1920, the pane 738 to 1152) */
static float reach_left(const char *name) { return !strcmp(name, "SystemOption_00") ? 1.2f : 0; }
static uint64_t pane_of(int i, int stale) { return stale ? root_pane(buttons_of[i]) : rd64(buttons_of[i] + BTN_HIT_PANE); }
/* The usable entry under a point of the picture, -1 none. A button's own layout can be several entries wide: the
   nearest centre then */
static int entry_at(int n, const Way *t, float left, float nx, float ny) {
    const int stale = hit_panes_stale(n, t);
    int found = -1;
    float best = 1e30f;
    for (int i = 0; i < n; i++) {
        const uint64_t pane = pane_of(i, stale);
        Box b;
        if (!usable(buttons_of[i]) || !pane_shown(pane) || !pane_box(pane, &b)) continue;
        if (!stale) b.cx -= b.hw * left, b.hw *= 1 + left;
        if (!box_has(&b, t, nx, ny)) continue;
        if (!stale) return i;
        const float dx = (t->ox + t->sx * b.cx - nx) * t->w, dy = (t->oy + t->sy * b.cy - ny) * t->h, d = dx * dx + dy * dy;
        if (d < best) best = d, found = i;
    }
    return found;
}
/* ---- the inventory's tabs ---- */
/* The pane of this name under (or at) pane, 0 none. What is not shown is passed over with all under it: the inventory has
   thousands of panes for the pages not open. left: the panes to look at, at most */
static uint64_t pane_named(uint64_t pane, const char *name, int depth, int *left) {
    if (depth > 12 || --*left < 0 || !object(pane, PANE_NAME + PANE_NAME_MAX) || !(rd8(pane + PANE_FLAG) & 1)) return 0;
    if (!strncmp((const char *)GP(pane + PANE_NAME), name, PANE_NAME_MAX)) return pane;
    const uint64_t head = pane + PANE_CHILDREN;
    int n = 0;
    for (uint64_t link = rd64(head + 8); link != head && n < 128; link = rd64(link + 8), n++) {
        if (!ok_at(link, 16)) return 0;
        const uint64_t found = pane_named(link - PANE_LINK, name, depth + 1, left);
        if (found) return found;
    }
    return 0;
}
/* (more: the box taken wider by that much on every side, in layout units) */
static int shown_at(uint64_t pane, const Way *t, float nx, float ny, float more) {
    Box b;
    if (!pane || !pane_shown(pane) || !pane_box(pane, &b)) return 0;
    b.hw += more, b.hh += more;
    return box_has(&b, t, nx, ny);
}
/* The inventory's row of tabs, in Pouch_00: Pa_Category_00 on, side by side in one pane, each with its icon, the open one with
   its name too (N_Text_00), and in the pane over that one the pictures of L and R (Pa_ButtonL_00, Pa_ButtonR_00) at the ends.
   The icons are 72 wide and 80 apart: TAB_GAP leaves nothing between them. What is under the point:
   a tab's number, TAB_L, TAB_R, or -1. open: the open tab's number, -1 where none shows its name */
enum { TAB_L = 100, TAB_R = 101, TABS_MAX = 16, TAB_PANES = 4000 };
#define TAB_GAP 4.0f
static int log_on(void);
static int tab_at(uint64_t scr, float nx, float ny, int *open) {
    const uint64_t lyt = rd64(scr + SCR_LAYOUT);
    int left = TAB_PANES, at = -1;
    *open = -1;
    const uint64_t first = ok_at(lyt, LYT_ROOT + 8) ? pane_named(rd64(lyt + LYT_ROOT), "Pa_Category_00", 0, &left) : 0;
    const uint64_t tabs = first ? rd64(first + PANE_PARENT) : 0, row = object(tabs, PANE_SIZE) ? rd64(tabs + PANE_PARENT) : 0;
    if (!row || !pane_shown(first)) {
        if (log_on()) hos_log("menu mouse: no row of tabs, %d panes looked at", TAB_PANES - left);
        return -1;
    }
    const Way t = way_of(scr);
    for (int i = 0; i < TABS_MAX; i++) {
        char name[PANE_NAME_MAX];
        snprintf(name, sizeof name, "Pa_Category_%02d", i);
        const uint64_t tab = pane_named(tabs, name, 0, &left);
        if (!tab) break;
        const uint64_t text = pane_named(tab, "N_Text_00", 0, &left);
        if (*open < 0 && text && pane_shown(text)) *open = i;
        if (at < 0 && shown_at(pane_named(tab, "P_Icon_00", 0, &left), &t, nx, ny, TAB_GAP)) at = i;
    }
    for (int i = 0; at < 0 && i < 2; i++) {
        const uint64_t end = pane_named(row, i ? "Pa_ButtonR_00" : "Pa_ButtonL_00", 0, &left);
        if (end && shown_at(pane_named(end, "T_Icon_00", 0, &left), &t, nx, ny, 0)) at = i ? TAB_R : TAB_L;
    }
    return at;
}

/* The focus asked to go to node, one of the focused screen's (nodes_of): moveBoxCursor's writes. Everything written to is
   looked at once more first. The request byte is one eui writes too: its bit is raised again until the focus is there */
static int move_focus(const Focus *f, uint64_t node) {
    const Focus now = focus_now();
    if (now.control != f->control || now.screen != f->screen || !node_ok(node, f->screen)) return 0;
    hos_guest_copy(f->control + CTL_RESERVED, &node, 8);
    hos_guest_copy(f->screen + SCR_RESERVED, &node, 8);
    __atomic_fetch_or((uint8_t *)GP(f->screen + SCR_REQUEST), 4, __ATOMIC_SEQ_CST);
    HOS_WRITTEN(GP(f->screen + SCR_REQUEST), 1);
    return 1;
}

/* Screens with a focus box that are play, not menus: the ability wheel, the D-pad strips, Autobuild's list, the Purah
   Pad's camera, and the map, whose cursor the stick moves */
static int play_screen(const char *name) {
    static const char *const names[] = {"ShortCutMainItem_00", "ShortCut_00", "AutoBuilder_00", "CameraPointer_00", "AppMap_00"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (!strcmp(name, names[i])) return 1;
    return 0;
}
/* What the open screens say (the map, the strips and the dialogue box have no focus box). The map: the Purah Pad's frame
   with AppMap_00 and the menu's background; the scope opens the frame and the map without that background. The Pad's
   camera: the frame and its pointer without the map */
typedef struct { int map, strip, camera, talk, title, load, hud; uint64_t hash; char list[1024]; } Screens;
static void scan(Screens *s) {
    memset(s, 0, sizeof *s);
    const uint64_t sm = screen_mgr();
    if (!sm) return;
    const int32_t n = (int32_t)rd32(sm + SM_COUNT);
    const uint64_t all = rd64(sm + SM_SCREENS);
    if (n <= 0 || n > MAX_SCREENS || !ok_at(all, 8ull * (uint64_t)n)) return;
    int frame = 0, map = 0, back = 0, point = 0;
    size_t len = 0;
    s->hash = 1469598103934665603ull;
    for (int32_t i = 0; i < n; i++) {
        const uint64_t scr = rd64(all + 8ull * (uint64_t)i);
        if (!is_open(scr, sm)) continue;
        char name[48];
        layout_name(rd64(scr + SCR_LAYOUT), name, sizeof name);
        frame |= !strcmp(name, "AppMenuOverlay_00"), map |= !strcmp(name, "AppMap_00");
        back |= !strcmp(name, "AppMenuBG_00"), point |= !strcmp(name, "CameraPointer_00");
        s->strip |= !strcmp(name, "ShortCut_00"), s->talk |= !strcmp(name, "MessageDialog_00");
        s->title |= !strcmp(name, "Title_00"), s->load |= !strcmp(name, "LoadingFade_00");
        s->hud |= !strcmp(name, "EnemyInfo_00") || !strcmp(name, "PlayerStatus_00");
        for (const char *c = name; *c; c++) s->hash = (s->hash ^ (uint8_t)*c) * 1099511628211ull;
        if (len < sizeof s->list - sizeof name - 1)
            len += (size_t)snprintf(s->list + len, sizeof s->list - len, "%s%s", len ? " " : "", name);
    }
    s->map = frame && map && back, s->camera = frame && point && !map && !back;
}

/* ---- the pointer on the picture ---- */
/* A point of the window as one of the picture (0..1 from its top left), 0 off it: the renderer's fit of the picture in the
   window (gpu/vk/vk_present_rect.h present_rect, bars at the sides or above and below) */
static int in_picture(int x, int y, int w, int h, double ratio, float *px, float *py) {
    if (w <= 0 || h <= 0 || !(ratio > 0)) return 0;
    double pw = w, ph = h;
    if ((double)w / h > ratio) pw = floor(h * ratio + 0.5);
    else ph = floor(w / ratio + 0.5);
    if (pw < 1 || ph < 1) return 0;
    *px = (float)((x + 0.5 - floor((w - pw) / 2)) / pw), *py = (float)((y + 0.5 - floor((h - ph) / 2)) / ph);
    return *px >= 0 && *px < 1 && *py >= 0 && *py < 1;
}
static double picture_ratio(void) {
    extern float hos_aspect_ratio;   /* (hos_main.c: the renderer's aspect_ratio, 0 the picture's own size) */
    void hos_totk_picture_size(uint32_t *w, uint32_t *h);
    if (hos_aspect_ratio > 0) return hos_aspect_ratio;
    uint32_t w = 0, h = 0;
    hos_totk_picture_size(&w, &h);
    return w && h ? (double)w / h : 16.0 / 9;
}
typedef struct { int on; float x, y; uint32_t pressed; int wheel; } Pointer;   /* (on: x, y are a point of the picture) */
static Pointer pointer_now(int script) {
    Pointer p = {0};
    static uint32_t held_was;
    if (script) {   /* (the input script's PX=, PY=, KEY_LBUTTON, KEY_RBUTTON, KEY_MBUTTON and WHEEL=: Windows' pointer is left alone) */
        uint32_t held = 0;
        float at[2] = {0, 0};
        p.on = hos_script_pointer(at, &held, &p.wheel);
        p.x = at[0] / 1920, p.y = at[1] / 1080;
        p.pressed = held & ~held_was;
        held_was = held;
        if (p.x < 0 || p.x >= 1 || p.y < 0 || p.y >= 1) p.on = 0;
        return p;
    }
#ifdef _WIN32
    int x, y, w, h;
    const int got = hos_mouse_game_pointer(&x, &y, &w, &h, &p.pressed, &p.wheel);
    p.on = got == 1 && in_picture(x, y, w, h, picture_ratio(), &p.x, &p.y);
#endif
    return p;
}

/* ---- the wheel: each notch one full tilt of a stick with rest after it, so the game sees one step a notch; a turn the
   other way drops the notches still waiting ---- */
enum { WHEEL_NONE, WHEEL_MENU, WHEEL_MAP, WHEEL_STRIP, WHEEL_CAMERA };
static int wheel_step(int64_t now, int notches, int where) {
    static const struct { int64_t push, rest; } timing[] = {
        [WHEEL_MENU] = {70 * MS, 50 * MS}, [WHEEL_MAP] = {100 * MS, 50 * MS}, [WHEEL_STRIP] = {32 * MS, 32 * MS},
        [WHEEL_CAMERA] = {100 * MS, 50 * MS}};
    enum { QUEUE = 4 };
    static int queued, dir, place;
    static int64_t until, none_since;
    if (where == WHEEL_NONE) {   /* (a menu's focus gap: the notches wait for its next screen) */
        if (!none_since) none_since = now;
        if (now - none_since > GAP_NS) queued = 0, place = WHEEL_NONE;
        dir = 0;
        return 0;
    }
    none_since = 0;
    if (where != place) queued = dir = 0, until = 0, place = where;
    if (notches) {
        if (queued && (notches > 0) != (queued > 0)) queued = 0;
        queued += notches;
        queued = queued > QUEUE ? QUEUE : queued < -QUEUE ? -QUEUE : queued;
    }
    if (dir) {
        if (now < until) return dir;
        dir = 0, until = now + timing[where].rest;
        return 0;
    }
    if (now < until || !queued) return 0;
    dir = queued > 0 ? 1 : -1;
    queued -= dir;
    until = now + timing[where].push;
    return dir;
}

/* ---- the log (HOS_TOTK_MENU_LOG=1) ---- */
static int log_on(void) {
    static int on = -1;
    if (on < 0) on = env_on("HOS_TOTK_MENU_LOG");
    return on;
}
static void log_entries(const Focus *f, const char *name) {
    const int n = nodes_of(f->screen);
    const Way t = way_of(f->screen);
    const int stale = hit_panes_stale(n, &t);
    hos_log("menu mouse: %s has the focus: %d entries, layout %gx%g, %s hit panes, draw transform %s; boxes on the picture as "
            "1920x1080, left top right bottom", name, n, t.w, t.h, stale ? "stale" : "own", t.scaled ? "scaled" : "plain");
    for (int i = 0, said = 0; i < n && said < 80; i++) {
        const uint64_t pane = pane_of(i, stale);
        char part[48];
        Box b;
        layout_name(rd64(buttons_of[i] + BTN_LAYOUT), part, sizeof part);
        const int shown = pane_shown(pane) && pane_box(pane, &b);
        if (!shown && nodes[i] != f->node) continue;
        if (!shown) memset(&b, 0, sizeof b);
        const float cx = t.ox + t.sx * b.cx, cy = t.oy + t.sy * b.cy, hw = t.sx * b.hw, hh = t.sy * b.hh;
        hos_log("menu mouse:   %3d %-28s %6.0f %6.0f %6.0f %6.0f%s%s%s", i, part, (cx - hw + 1) * 960, (1 - cy - hh) * 540,
                (cx + hw + 1) * 960, (1 - cy + hh) * 540, usable(buttons_of[i]) ? "" : " not usable", shown ? "" : " not shown",
                nodes[i] == f->node ? " <- focus" : "");
        said++;
    }
}
/* HOS_TOTK_MENU_PANES=1: every shown pane of the open screens with its name and box, once a menu stands. For finding what
   the game calls a thing it draws */
static void log_panes_of(uint64_t pane, const Way *t, int depth, int *left) {
    Box b;
    if (depth > 12 || *left <= 0 || !object(pane, PANE_NAME + PANE_NAME_MAX) || !pane_shown(pane) || !pane_box(pane, &b)) return;
    char name[PANE_NAME_MAX + 1] = "";
    memcpy(name, GP(pane + PANE_NAME), PANE_NAME_MAX);
    const float cx = t->ox + t->sx * b.cx, cy = t->oy + t->sy * b.cy, hw = t->sx * b.hw, hh = t->sy * b.hh;
    --*left;
    hos_log("menu pane: %*s%s %.0f %.0f %.0f %.0f alpha %u", depth * 2, "", name, (cx - hw + 1) * 960, (1 - cy - hh) * 540,
            (cx + hw + 1) * 960, (1 - cy + hh) * 540, rd8(pane + PANE_ALPHA));
    const uint64_t head = pane + PANE_CHILDREN;
    int n = 0;
    for (uint64_t link = rd64(head + 8); link != head && n < 128; link = rd64(link + 8), n++) {
        if (!ok_at(link, 16)) return;
        log_panes_of(link - PANE_LINK, t, depth + 1, left);
    }
}
static void log_panes(void) {
    static int on = -1;
    if (on < 0) on = env_on("HOS_TOTK_MENU_PANES");
    const uint64_t sm = on ? screen_mgr() : 0;
    const int32_t n = sm ? (int32_t)rd32(sm + SM_COUNT) : 0;
    const uint64_t all = sm ? rd64(sm + SM_SCREENS) : 0;
    if (n <= 0 || n > MAX_SCREENS || !ok_at(all, 8ull * (uint64_t)n)) return;
    for (int32_t i = 0; i < n; i++) {
        const uint64_t scr = rd64(all + 8ull * (uint64_t)i);
        if (!is_open(scr, sm)) continue;
        const uint64_t lyt = rd64(scr + SCR_LAYOUT);
        char name[48];
        layout_name(lyt, name, sizeof name);
        const Way t = way_of(scr);
        int left = 400;
        hos_log("menu pane: == %s", name);
        if (ok_at(lyt, LYT_ROOT + 8)) log_panes_of(rd64(lyt + LYT_ROOT), &t, 0, &left);
    }
}
static void log_changes(const Screens *s, const Focus *f, const char *name, int64_t now) {
    static uint64_t hash, screen, listed, node;
    static int64_t since;
    if (s->hash != hash) hash = s->hash, since = now, listed = 0, hos_log("menu mouse: open screens: %s", s->list[0] ? s->list : "none");
    if (f->screen != screen) {
        screen = f->screen, since = now, listed = 0;
        if (!screen) hos_log("menu mouse: no screen has the focus");
    }
    /* (the entries once the screen has stood for half a second: opening, its panes still move) */
    if (screen && listed != screen && now - since >= 500 * MS) listed = screen, node = f->node, log_entries(f, name), log_panes();
    if (listed && f->node != node) {
        node = f->node;
        const int n = nodes_of(screen);
        for (int i = 0; i < n; i++) if (nodes[i] == node) hos_log("menu mouse: the focus is on entry %d", i);
    }
}

/* ---- once a pad read ---- */
static SRWLOCK menu_lock = SRWLOCK_INIT;
static volatile LONG published;          /* (the state of the last read, for a reader that finds the lock taken) */
static uint64_t press_bits;              /* (a click's button, held until press_over) */
static int64_t press_from;
static LONG64 press_present;
extern volatile LONG64 hos_present_count;

static void press(uint64_t bit, int64_t now) {
    press_bits = bit, press_from = now, press_present = __atomic_load_n(&hos_present_count, __ATOMIC_RELAXED);
}
static int press_over(int64_t now) {
    return now - press_from >= HOLD_MAX_NS ||
           (now - press_from >= HOLD_NS && __atomic_load_n(&hos_present_count, __ATOMIC_RELAXED) - press_present >= HOLD_FRAMES);
}

/* A click on a tab: the game turns them one at a time with L and R, so those are pressed until the tab clicked is open */
static struct { int on, to, was, again; int64_t since; } turn;
static void turn_tabs(uint64_t scr, int64_t now) {
    if (!turn.on || press_bits) return;
    int open = -1;
    if (scr) tab_at(scr, 2, 2, &open);
    if (now - turn.since > TURN_NS && (turn.again++ || open < 0)) turn.on = 0;   /* (closed, or a press that does nothing) */
    else if (open == turn.to) turn.on = 0;
    else if (open >= 0 && (open != turn.was || now - turn.since > TURN_NS)) {
        if (open != turn.was) turn.again = 0;
        turn.was = open, turn.since = now;
        press(open < turn.to ? BIT_R : BIT_L, now);
    }
}
/* (whether the click was the tabs') */
static int click_tab(uint64_t scr, const Pointer *p, int64_t now) {
    int open;
    const int at = tab_at(scr, p->x * 2 - 1, 1 - p->y * 2, &open);
    if (log_on()) hos_log("menu mouse: click at %.0f,%.0f: tab %d, open %d", p->x * 1920, p->y * 1080, at, open);
    if (at < 0) return 0;
    if (at >= TAB_L) press(at == TAB_R ? BIT_R : BIT_L, now);
    else if (open >= 0 && at != open) turn.on = 1, turn.to = at, turn.was = -1, turn.again = 0, turn.since = now, turn_tabs(scr, now);
    return 1;
}

/* The pointer over the focused screen's entries: the entry under it takes the focus, a left click is A on it once the
   focus is there, a right click B */
static void point(const Focus *f, const char *name, const Pointer *p, int64_t now, int gap, int menu) {
    static uint64_t wanted, last_node, pointed;
    static int64_t wanted_until;
    static float last_x = -1, last_y = -1, anchor_x, anchor_y;
    static int anchored;
    if (gap) return;   /* (a click's focus waits for the menu's next screen) */
    if (!menu) {
        wanted = last_node = pointed = 0, anchored = 0, last_x = last_y = -1, turn.on = 0;
        return;
    }
    const int tabs = !strcmp(name, "Pouch_00");
    if (p->pressed) turn.on = 0;   /* (another click: that one counts) */
    turn_tabs(tabs ? f->screen : 0, now);
    if (press_bits || turn.on) return;
    if (wanted) {
        if (f->node == wanted) wanted = 0, press(BIT_A, now);
        else if (now > wanted_until || !move_focus(f, wanted)) wanted = 0;
        return;
    }
    if (p->pressed & HOS_MOUSE_RIGHT) { press(BIT_B, now); return; }
    if (p->pressed & HOS_MOUSE_MIDDLE) { press(BIT_Y, now); return; }   /* (Y's key is the left button, A here) */
    if (!p->on) return;
    const int click = (p->pressed & HOS_MOUSE_LEFT) != 0;
    if (click && tabs && click_tab(f->screen, p, now)) return;
    /* (the focus moved to another entry than the pointer's, by the wheel or the keys: the pointer takes it back only
       after it left a small zone around where it was then, so a hand resting on the mouse does not undo a scroll) */
    if (f->node != last_node) {
        if (f->node != pointed) anchored = 1, anchor_x = p->x, anchor_y = p->y;
        last_node = f->node;
    }
    if (p->x == last_x && p->y == last_y && !click) return;
    last_x = p->x, last_y = p->y;
    if (anchored && !click && fabsf(p->x - anchor_x) * 1920 < DEAD_ZONE && fabsf(p->y - anchor_y) * 1080 < DEAD_ZONE) return;
    anchored = 0;
    const Way t = way_of(f->screen);
    const int n = nodes_of(f->screen), at = entry_at(n, &t, reach_left(name), p->x * 2 - 1, 1 - p->y * 2);
    if (click && log_on()) hos_log("menu mouse: click at %.0f,%.0f: entry %d", p->x * 1920, p->y * 1080, at);
    if (at < 0) return;
    pointed = nodes[at];
    if (pointed == f->node) {
        if (click) press(BIT_A, now);
    } else if (move_focus(f, pointed) && click) {
        wanted = pointed, wanted_until = now + ASK_NS;
    }
}

/* Which button pictures are the mouse's in a menu. The pictures are one set for the whole screen, so a page that tells the
   play's controls keeps the play's keys: the System tab (its entries are plain buttons, the other tabs' are not) and Special
   Controls, and the Options, whose texts name B. The keys for A and B work in every menu; Y's, the left button, does not, so
   Y is the middle one wherever a page does not tell the controls */
enum { PICTURES_AB = 1, PICTURES_Y = 2 };
static volatile int pictures;
static int pictures_of(const Focus *f, const char *name) {
    if (!strcmp(name, "SystemActionGuide_00")) return 0;
    if (strcmp(name, "Pouch_00")) return PICTURES_Y;
    char entry[48] = "";
    layout_name(rd64(rd64(f->node + NODE_BUTTON) + BTN_LAYOUT), entry, sizeof entry);
    return strcmp(entry, "PaCommonBtnThin_00") ? PICTURES_AB | PICTURES_Y : 0;
}

/* (host/nn_hid.c read_input) The state of the game's menus for this read of the player's pad, HOS_TOTK_MENU_*. used: the
   player's keys and mouse count now (the window in front, the Insert menu closed); kbm: they were the device used last.
   taps gets the clicks' buttons and stick the wheel's pushes */
int hos_totk_menu_read(int used, int kbm, int script, uint64_t *taps, int32_t stick[4]) {
    if (!hos_game_is_totk()) return HOS_TOTK_MENU_NONE;
    if (!TryAcquireSRWLockExclusive(&menu_lock)) return (int)__atomic_load_n(&published, __ATOMIC_RELAXED);
    static Screens seen;
    static int64_t scanned, menu_seen, talk_seen;
    static int shown;   /* (the window's pointer is a menu's: hos_mouse_game_menu) */
    const int64_t now = hos_now_ns();
    const int menus = HOS_SETTING(menu_mouse, 1), talks = HOS_SETTING(talk_mouse, 0);
    int state = HOS_TOTK_MENU_NONE, shown_as = pictures;   /* (a tab turned: the pictures of the one before stay) */
    if ((menus || talks || log_on()) && !hos_totk_quickload_running()) {   /* (quick load presses through the menus itself) */
        if (!scanned || now - scanned >= SCAN_NS) scanned = now, scan(&seen);
        const Focus f = focus_now();
        char name[48] = "";
        if (f.screen) layout_name(rd64(f.screen + SCR_LAYOUT), name, sizeof name);
        if (log_on()) log_changes(&seen, &f, name, now);
        const int box = f.screen && !seen.map && !play_screen(name), menu = menus && kbm && box;
        if (menu) menu_seen = now;
        const int gap = menus && kbm && !f.screen && !seen.map && menu_seen && now - menu_seen < GAP_NS;
        if (!gap) shown_as = menu ? pictures_of(&f, name) : menus && kbm && seen.map ? PICTURES_AB : 0;
        if (seen.talk) talk_seen = now;
        if (menu || gap) state = HOS_TOTK_MENU_POINTER;
        else if (menus && seen.map) state = HOS_TOTK_MENU_MAP;
        else if (talks && talk_seen && now - talk_seen < TALK_GAP_NS) state = HOS_TOTK_MENU_TALK;
        static int said;   /* (a bit each state: the first menu and the first map of a run are said) */
        if (state != HOS_TOTK_MENU_NONE && !gap && !(said >> state & 1))
            said |= 1 << state, hos_log("menu mouse: %s", state == HOS_TOTK_MENU_POINTER ? "the pointer is on in the game's menus"
                                        : state == HOS_TOTK_MENU_MAP ? "the map is open: the mouse moves its cursor, the wheel zooms"
                                                                     : "a dialogue box: left click is B, right click A");
        Pointer p = {0};
#ifdef _WIN32
        /* (kept while the window is behind: back in front the menu still has the pointer) */
        if (state == HOS_TOTK_MENU_POINTER && !script) hos_mouse_game_menu(), shown = 1;
        else if (shown) shown = 0, hos_mouse_game_menu_gone();
#endif
        const int where = !menus ? WHEEL_NONE : seen.map ? WHEEL_MAP : seen.strip ? WHEEL_STRIP : seen.camera ? WHEEL_CAMERA
                                              : box && kbm ? WHEEL_MENU : WHEEL_NONE;
        if (used) {
            if (state == HOS_TOTK_MENU_POINTER || script) p = pointer_now(script);
#ifdef _WIN32
            else if (where != WHEEL_NONE) p.wheel = hos_mouse_wheel_take();   /* (the mouse stays the game's: its wheel alone) */
#endif
            point(&f, name, &p, now, gap, menu);
        }
        const int push = wheel_step(now, p.wheel, used ? where : WHEEL_NONE);
        if (push && where == WHEEL_MENU) stick[1] = push * 32767;
        if (push && where == WHEEL_MAP) stick[3] = push * 32767;
        if (push && where == WHEEL_STRIP) stick[2] = -push * 32767;   /* (away from the player: left) */
        if (push && where == WHEEL_CAMERA) *taps |= push > 0 ? BIT_UP : BIT_DOWN;
    }
#ifdef _WIN32
    else if (shown) shown = 0, hos_mouse_game_menu_gone();
#endif
    __atomic_store_n(&pictures, state == HOS_TOTK_MENU_NONE ? 0 : shown_as, __ATOMIC_RELAXED);
    if (press_bits && press_over(now)) press_bits = 0;
    if (used) *taps |= press_bits;
    __atomic_store_n(&published, state, __ATOMIC_RELAXED);
    ReleaseSRWLockExclusive(&menu_lock);
    return state;
}

/* (host/totk_triggers.c) 1 while one of the game's screens has the player: the map, a dialogue box, the Purah Pad's camera, a
   quick strip, or any screen with the focus box. Read as often as the menus' mouse reads them, whatever its rows say */
int hos_totk_menu_open(void) {
    static Screens at;   /* (menu_lock) */
    static int64_t scanned;
    static int open;
    AcquireSRWLockExclusive(&menu_lock);
    const int64_t now = hos_now_ns();
    if (!scanned || now - scanned >= SCAN_NS) {
        scanned = now, scan(&at);
        /* (the title screen has a Link of its own: no play from there, or from the start, until play's own display is up) */
        static int outside = 1;
        if (at.title) outside = 1;
        else if (at.hud) outside = 0;
        open = outside || at.load || at.map || at.strip || at.camera || at.talk || focus_now().screen;
    }
    const int is = open;
    ReleaseSRWLockExclusive(&menu_lock);
    return is;
}

/* (prompts.c hos_prompts_live) The keys the button pictures show, one a Switch button in HOS_SW_*'s order, where the mouse has
   the menu: its buttons as they are there (pictures_of), not what they do in play */
void hos_totk_menu_keys(int *key) {
    enum { A, B, X, Y, LEFT = 1, RIGHT = 2, MIDDLE = 4 };   /* (HOS_SW_*; the buttons as Windows numbers them, VK_LBUTTON on) */
    const int shown = __atomic_load_n(&pictures, __ATOMIC_RELAXED);
    if (shown & PICTURES_AB) key[A] = LEFT, key[B] = RIGHT;
    if (shown & PICTURES_Y) key[Y] = MIDDLE;
}

/* (host/nn_hid.c read_input, after the captured mouse's buttons are read) On the map and, with its row on, in dialogue a
   click of the captured mouse is A or B, not what the button does in play. What a press is, it stays until it is let go,
   and one whose screen closed is nothing: it neither presses the menu's button in the world nor the world's there.
   counts: the left and the right button down, from a press the game got; cleared where the press is a menu's */
void hos_totk_menu_clicks(int state, int counts[2], uint64_t *taps) {
    static int was[2], as[2];   /* (as: the state the press was made in) */
    for (int i = 0; i < 2; i++) {
        const int down = counts[i];
        if (down && !was[i]) as[i] = state;
        was[i] = down;
        if (!down || (as[i] != HOS_TOTK_MENU_MAP && as[i] != HOS_TOTK_MENU_TALK)) continue;
        counts[i] = 0;
        if (as[i] == state) *taps |= (i == 0) == (state == HOS_TOTK_MENU_MAP) ? BIT_A : BIT_B;
    }
}
