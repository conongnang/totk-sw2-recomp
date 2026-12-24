"""The mouse in TotK's own menus (host/totk_menu.c, compiled whole with a made-up game).

The game here is a few pages of guest memory: the words of code the file checks for, a ScreenMgr with its BoxCursorMgr,
one focused screen of four entries, the map and the dialogue box. The harness does what the game does with the focus
asked for (the control takes the reserved node) and moves the clock and the present count.

- a point of the window is a point of the picture at 16:9, 21:9 and 32:9, with bars at the sides or above and below;
- the entry under the pointer is asked for with moveBoxCursor's three writes, and nothing else in memory changes; one
  that is not usable, or whose pane or a parent of it is hidden, is not;
- a left click is A once the focus is on the entry, long enough for the game at 10 frames a second; a right click B, a middle
  click Y;
- the wheel is one push of the stick a notch; a hand resting on the mouse does not take a scrolled focus back;
- the inventory's tabs: a click on L or R is that button, one on a tab presses L or R until that tab is open, waits for the
  game between them, stops where the game turns none, and at another click;
- the map: left click A, right click B, the wheel the right stick; in dialogue only with its row on, left B, right A;
  a press whose screen closed is neither the menu's button nor the button's own;
- off, for a controller's player, while quick load presses, and for every broken object (a vtable outside the image, a
  node of another screen, a list that does not hold together, another BoxCursorMgr, a closed screen, other code): no
  write at all.

python -I -B tests/test_totk_menu_mouse.py [--cc CC] [--source host/totk_menu.c]
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
RUN_ALL_SKIP = {"linux": "the pointer comes from the Windows window"}
ROOT = Path(__file__).resolve().parents[1]

A64 = r'''
#ifndef A64_H
#define A64_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct GuestContext { uint64_t x[32]; } Ctx;
void *test_ptr(uint64_t a);
#define A64_PTR(a) test_ptr(a)
#endif
'''
HARNESS = r'''
#include "@SOURCE@"
#include <stdlib.h>

/* guest memory: 64 KB pages; only pages made by put() are mapped */
static struct { uint64_t page; uint8_t *mem; } pages[64];
static int npages;
static uint8_t *page_of(uint64_t a, int make) {
    for (int i = 0; i < npages; i++) if (pages[i].page == a >> 16) return pages[i].mem;
    if (!make) return NULL;
    pages[npages].page = a >> 16, pages[npages].mem = calloc(1, 65536);
    return pages[npages++].mem;
}
void *test_ptr(uint64_t a) {
    uint8_t *m = page_of(a, 0);
    if (!m) { printf("FAIL: unmapped guest address %#llx touched\n", (unsigned long long)a); exit(1); }
    return m + (a & 0xffff);
}
int hos_mem_region(uint64_t a, uint64_t n) {
    if (!n || !page_of(a, 0) || !page_of(a + n - 1, 0)) return 0;
    return a >= 0x80020000ull && a < 0x83d00000ull ? 1 : 3;
}
static void put64(uint64_t a, uint64_t v) { memcpy(page_of(a, 1) + (a & 0xffff), &v, 8); }
static void put32(uint64_t a, uint32_t v) { memcpy(page_of(a, 1) + (a & 0xffff), &v, 4); }
static void putf(uint64_t a, float v) { memcpy(page_of(a, 1) + (a & 0xffff), &v, 4); }
static void put8(uint64_t a, uint8_t v) { page_of(a, 1)[a & 0xffff] = v; }
static uint64_t sum(void) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < npages; i++) for (int k = 0; k < 65536; k++) h = (h ^ pages[i].mem[k]) * 1099511628211ull;
    return h;
}

static char logs[1 << 16];
static int64_t now = 1000000000;
static LsSettings set;
static int menu_calls, gone_calls, quickload;
static struct { int got, x, y, w, h, wheel; uint32_t pressed; } win = {1, 0, 0, 1920, 1080, 0, 0};
static struct { int has, wheel; float x, y; uint32_t held; } scr_in;
volatile LONG64 hos_present_count;
float hos_aspect_ratio;
static uint32_t pic_w = 2560, pic_h = 1440;
void hos_totk_picture_size(uint32_t *w, uint32_t *h) { *w = pic_w, *h = pic_h; }
int hos_game_is_totk(void) { return 1; }
const LsSettings *game_settings(void) { return &set; }
int64_t hos_now_ns(void) { return now; }
void hos_log(const char *fmt, ...) {
    const size_t at = strlen(logs);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(logs + at, sizeof logs - at - 1, fmt, ap);
    va_end(ap);
    strcat(logs, "\n");
}
int hos_totk_quickload_running(void) { return quickload; }
void hos_mouse_game_menu(void) { menu_calls++; }
void hos_mouse_game_menu_gone(void) { gone_calls++; }
int hos_mouse_game_pointer(int *x, int *y, int *w, int *h, uint32_t *pressed, int *wheel) {
    *x = win.x, *y = win.y, *w = win.w, *h = win.h, *pressed = win.pressed, *wheel = win.wheel;
    win.pressed = 0, win.wheel = 0;
    return win.got;
}
int hos_mouse_wheel_take(void) { const int n = win.wheel; win.wheel = 0; return n; }
int hos_script_pointer(float at[2], uint32_t *held, int *wheel) {
    at[0] = scr_in.x, at[1] = scr_in.y, *held = scr_in.held, *wheel = scr_in.wheel;
    scr_in.wheel = 0;
    return scr_in.has;
}
#if defined(A64_WRITE_TRACK)
void hos_mark_written(const void *p, size_t n) { (void)p, (void)n; }
#endif

static void failed(int line, const char *what) { printf("FAIL: line %d: %s\nlog:\n%s", line, what, logs); exit(1); }
#define CHECK(x) ((x) ? (void)0 : failed(__LINE__, #x))
#define VT 0x83a00000ull       /* a vtable of any class, in the image */
#define BM_VT 0x83a7fb18ull
#define H 0x1000000000ull
#define SM (H)
#define BM (H + 0x1000)
#define CTL (H + 0x1100)
#define ALL (H + 0x2000)
#define SCR(i) (H + 0x3000 + 0x400 * (uint64_t)(i))      /* 0 the menu, 1 the map, 2 the frame, 3 the background, 4 dialogue */
#define LYT(i) (H + 0x5000 + 0x100 * (uint64_t)(i))
#define NAME(i) (H + 0x6000 + 0x40 * (uint64_t)(i))
#define DI(i) (H + 0x7000 + 0x100 * (uint64_t)(i))
#define NODE(i) (H + 0x8000 + 0x40 * (uint64_t)(i))
#define BTN(i) (H + 0x9000 + 0x80 * (uint64_t)(i))
#define PANE(i) (H + 0xa000 + 0x100 * (uint64_t)(i))     /* the entries' hit panes; 8 their parent */
#define ROOT_PANE(i) (H + 0xb000 + 0x100 * (uint64_t)(i))
#define BLYT(i) (H + 0xc000 + 0x100 * (uint64_t)(i))
#define TPANE(i) (H + 0x20000 + 0x100 * (uint64_t)(i))   /* the inventory's panes: 0 the root, 1 the row, 2 L, 3 R, 4 on the tabs, 33 the tabs' own */
#define LINK 0x8
#define N 4

static void pane(uint64_t p, uint64_t parent, float x, float y, float w, float h) {
    put64(p, VT), put64(p + PANE_PARENT, parent), putf(p + PANE_EXTENT, w), putf(p + PANE_EXTENT + 4, h);
    put8(p + PANE_FLAG, 1), put8(p + PANE_ALPHA, 255), put8(p + PANE_BASE, 0);
    putf(p + PANE_MTX, 1), putf(p + PANE_MTX + 0x14, 1), putf(p + PANE_MTX + 0xc, x), putf(p + PANE_MTX + 0x1c, y);
}
/* the pane the last child of its parent, with a name */
static void child(uint64_t p, uint64_t parent, const char *name) {
    char n[24] = "";
    memcpy(n, name, strlen(name)), memcpy(GP(p + PANE_NAME), n, 24);
    put64(p + PANE_CHILDREN, p + PANE_CHILDREN), put64(p + PANE_CHILDREN + 8, p + PANE_CHILDREN);
    if (!parent) return;
    const uint64_t head = parent + PANE_CHILDREN, last = rd64(head), link = p + PANE_LINK;
    put64(link, last), put64(link + 8, head), put64(last + 8, link), put64(head, link);
}
/* the inventory's row of 4 tabs at x 200, 280, 360, 440 and y 80 of the picture, L at 140, R at 500 */
#define TABS 4
static int tab_open;
static void tab_opens(int i) {
    tab_open = i;
    for (int k = 0; k < TABS; k++) put8(TPANE(6 + 3 * k) + PANE_FLAG, k == i);
}
static void inventory(void) {
    memcpy(GP(NAME(0)), "Pouch_00", 9);
    put64(NAME(5), 0), memcpy(GP(NAME(5)), "PaPouchBtn_00", 14), put64(BLYT(0) + LYT_NAME, NAME(5));
    put64(LYT(0) + LYT_ROOT, TPANE(0));
    put64(TPANE(0), VT), child(TPANE(0), 0, "RootPane"), pane(TPANE(0), 0, 0, 0, 1920, 1080);
    /* (the pages not open, before the row: thousands of panes under a hidden one, here two lists that go round for ever) */
    put64(TPANE(30), VT), child(TPANE(30), TPANE(0), "N_Page_00"), pane(TPANE(30), TPANE(0), 0, 0, 1920, 1080), put8(TPANE(30) + PANE_FLAG, 0);
    put64(TPANE(31), VT), child(TPANE(31), TPANE(30), "N_Item_00"), pane(TPANE(31), TPANE(30), 0, 0, 100, 100);
    put64(TPANE(32), VT), child(TPANE(32), TPANE(31), "P_Item_00"), pane(TPANE(32), TPANE(31), 0, 0, 100, 100);
    for (int i = 31; i < 33; i++) put64(TPANE(i) + PANE_LINK + 8, TPANE(i) + PANE_LINK);
    put64(TPANE(1), VT), child(TPANE(1), TPANE(0), "N_InOut_01"), pane(TPANE(1), TPANE(0), -640, 460, 500, 90);
    put64(TPANE(33), VT), child(TPANE(33), TPANE(1), "A_Align_00"), pane(TPANE(33), TPANE(1), -640, 460, 500, 40);
    for (int i = 0; i < 2; i++) {
        const uint64_t end = TPANE(2 + i), icon = TPANE(20 + i);
        put64(end, VT), child(end, TPANE(1), i ? "Pa_ButtonR_00" : "Pa_ButtonL_00"), pane(end, TPANE(1), i ? -460 : -820, 460, 54, 70);
        put64(icon, VT), child(icon, end, "T_Icon_00"), pane(icon, end, i ? -460 : -820, 460, 54, 60);
    }
    for (int i = 0; i < TABS; i++) {
        const uint64_t tab = TPANE(4 + 3 * i), icon = tab + 0x100, text = tab + 0x200;
        char name[24];
        snprintf(name, sizeof name, "Pa_Category_%02d", i);
        put64(tab, VT), child(tab, TPANE(33), name), pane(tab, TPANE(33), -760 + 80 * (float)i, 460, 316, 144);
        put64(icon, VT), child(icon, tab, "P_Icon_00"), pane(icon, tab, -760 + 80 * (float)i, 460, 72, 72);
        put64(text, VT), child(text, tab, "N_Text_00"), pane(text, tab, -760 + 80 * (float)i, 460, 30, 40);
    }
    tab_opens(0);
}
/* a draw transform: the layout drawn at scale k about (ox, oy) of the picture (-1..1), for a layout of w x h */
static void draw(uint64_t di, float w, float h, float k, float ox, float oy) {
    for (int i = 0; i < 16; i++) putf(di + DI_PROJ + 4 * (uint64_t)i, 0);
    for (int i = 0; i < 12; i++) putf(di + DI_VIEW + 4 * (uint64_t)i, 0);
    putf(di + DI_PROJ, 2 / w), putf(di + DI_PROJ + 20, 2 / h), putf(di + DI_PROJ + 40, 1), putf(di + DI_PROJ + 60, 1);
    putf(di + DI_VIEW, k), putf(di + DI_VIEW + 20, k), putf(di + DI_VIEW + 40, 1);
    putf(di + DI_VIEW + 12, ox * w / 2), putf(di + DI_VIEW + 28, oy * h / 2);
}
static void world(void) {
    static const char *const names[] = {"SystemLoadList_00", "AppMap_00", "AppMenuOverlay_00", "AppMenuBG_00", "MessageDialog_00"};
    for (int i = 0; i < npages; i++) memset(pages[i].mem, 0, 65536);
    for (size_t i = 0; i < sizeof expect / sizeof *expect; i++)
        for (uint32_t k = 0; k < expect[i].n; k++) put32(expect[i].at + 4 * (uint64_t)k, expect[i].w[k]);
    put64(VT, 1), put64(BM_VT + 0x20, MOVE_BOX_CURSOR);
    put64(SCREEN_MGR, SM);
    put32(SM + SM_COUNT, 5), put64(SM + SM_SCREENS, ALL), put64(SM + SM_BOX_MGR, BM);
    put64(BM, BM_VT), put64(BM + BM_SCREEN_MGR, SM), put64(BM + BM_CONTROLS, CTL);
    put64(CTL, VT), put64(CTL + CTL_ACTIVE, NODE(0));
    for (int i = 0; i < 5; i++) {
        put64(ALL + 8 * (uint64_t)i, SCR(i));
        put64(SCR(i), VT), put64(SCR(i) + SCR_MGR, SM), put64(SCR(i) + SCR_LAYOUT, LYT(i)), put64(SCR(i) + SCR_DRAW_INFO, DI(i));
        put8(SCR(i) + SCR_STATE, i == 0 ? 2 : 0);
        putf(LYT(i) + LYT_SIZE, 1920), putf(LYT(i) + LYT_SIZE + 4, 1080), put64(LYT(i) + LYT_NAME, NAME(i));
        memcpy(GP(NAME(i)), names[i], strlen(names[i]) + 1);
        draw(DI(i), 1920, 1080, 1, 0, 0);
    }
    /* four entries 400 x 80 in a column down the middle, their centres at y 300, 200, 100, 0 */
    const uint64_t head = SCR(0) + SCR_NODES;
    put32(SCR(0) + SCR_NODE_LINK, LINK);
    put64(head + 8, NODE(0) + LINK), put64(head, NODE(N - 1) + LINK);
    pane(PANE(8), 0, 0, 0, 1920, 1080);
    for (int i = 0; i < N; i++) {
        put64(NODE(i), VT), put64(NODE(i) + NODE_SCREEN, SCR(0)), put64(NODE(i) + NODE_BUTTON, BTN(i));
        put64(NODE(i) + LINK, i ? NODE(i - 1) + LINK : head), put64(NODE(i) + LINK + 8, i < N - 1 ? NODE(i + 1) + LINK : head);
        put64(BTN(i), VT), put32(BTN(i) + BTN_FLAGS, 0x2201f), put64(BTN(i) + BTN_HIT_PANE, PANE(i)), put64(BTN(i) + BTN_LAYOUT, BLYT(i));
        put64(BLYT(i) + LYT_ROOT, ROOT_PANE(i)), put64(BLYT(i) + LYT_NAME, NAME(0));
        pane(PANE(i), PANE(8), 0, 300 - 100 * (float)i, 400, 80);
        pane(ROOT_PANE(i), PANE(8), 0, 300 - 100 * (float)i, 900, 260);
    }
}
static uint64_t bits;
static int32_t st[4];
static int kbm = 1, used = 1, script;
static int read_pad(int ms) {
    now += ms * 1000000LL;
    bits = 0, memset(st, 0, sizeof st);
    return hos_totk_menu_read(used, kbm, script, &bits, st);
}
static void at(float x, float y) { win.x = (int)x, win.y = (int)y; }   /* (the window is 1920 x 1080) */
static uint64_t asked(void) { return rd64(CTL + CTL_RESERVED); }
static void game_takes(void) {   /* the game's BoxCursorControl at its next update */
    if (asked()) put64(CTL + CTL_ACTIVE, asked()), put64(CTL + CTL_RESERVED, 0);
    put8(SCR(0) + SCR_REQUEST, 0);
}
static void rest(void) {   /* no menu for long enough that nothing of the last case is left */
    put8(SCR(0) + SCR_STATE, 0);
    win.pressed = 0, win.wheel = 0, win.got = 1, at(5, 5);
    hos_present_count += 100;
    for (int i = 0; i < 20; i++) read_pad(100);
    world();
    read_pad(100);
}
static void refused(int line) {   /* the pointer over entry 2, clicked: nothing is written, nothing pressed */
    const uint64_t before = sum();
    for (int i = 0; i < 12; i++) {
        at(960, 440 + i), win.pressed = i == 6 ? HOS_MOUSE_LEFT : 0;
        read_pad(16);
        if (sum() != before || bits) { printf("FAIL: line %d: a broken menu was written to or pressed\n", line); exit(1); }
    }
}
/* a click there, then the game at 60 frames a second, which turns a tab 5 frames after each press it sees; the presses seen */
static int turned(float x, float y, int works, char *out) {
    int seen = 0, wait = 0, by = 0;
    uint64_t was = 0;
    at(x, y), win.pressed = HOS_MOUSE_LEFT;
    for (int i = 0; i < 300; i++) {
        hos_present_count++, read_pad(16);
        const uint64_t down = bits & ~was;
        was = bits;
        if (down) out[seen++] = down == BIT_L ? 'L' : down == BIT_R ? 'R' : down == BIT_A ? 'A' : '?', wait = 5, by = down == BIT_R ? 1 : -1;
        if (wait && !--wait && works) tab_opens((tab_open + by + TABS) % TABS);
    }
    out[seen] = 0;
    return seen;
}
#define REFUSED() refused(__LINE__)
static int keys_are(int a, int b, int x, int y) {   /* the keys shown for A, B, X and Y, of a player whose Y is the left button */
    int key[4] = {'E', 16, 32, 1};
    hos_totk_menu_keys(key);
    return key[0] == a && key[1] == b && key[2] == x && key[3] == y;
}

int main(void) {
    set.menu_mouse = 1;
    float px, py;
    /* the picture in the window */
    CHECK(in_picture(960, 540, 1920, 1080, 16.0 / 9, &px, &py) && fabsf(px - .5f) < .001f && fabsf(py - .5f) < .001f);
    CHECK(!in_picture(200, 500, 3440, 1440, 16.0 / 9, &px, &py));                  /* 21:9, a 16:9 picture: the left bar */
    CHECK(in_picture(440, 0, 3440, 1440, 16.0 / 9, &px, &py) && px < .001f);
    CHECK(in_picture(0, 0, 3440, 1440, 3440.0 / 1440, &px, &py) && px < .001f && py < .001f);
    CHECK(!in_picture(960, 100, 1920, 1080, 32.0 / 9, &px, &py));                  /* a 32:9 picture in a 16:9 window: the bar above */
    CHECK(in_picture(480, 540, 1920, 1080, 32.0 / 9, &px, &py) && fabsf(px - .25f) < .001f && fabsf(py - .5f) < .001f);
    CHECK(!in_picture(1920, 540, 1920, 1080, 16.0 / 9, &px, &py) && !in_picture(1, 1, 0, 0, 16.0 / 9, &px, &py));

    /* the entry under the pointer takes the focus, with the three writes alone */
    CHECK(keys_are('E', 16, 32, 1));   /* (the pictures' keys: no menu, the controls' own) */
    world();
    at(5, 5);
    CHECK(read_pad(16) == HOS_TOTK_MENU_POINTER && menu_calls > 0 && !asked());
    CHECK(keys_are('E', 16, 32, 4));
    at(960, 440);   /* entry 2: y 100 above the centre */
    const uint64_t before = sum();
    read_pad(16);
    CHECK(asked() == NODE(2) && rd64(SCR(0) + SCR_RESERVED) == NODE(2) && rd8(SCR(0) + SCR_REQUEST) == 4 && !bits);
    put64(CTL + CTL_RESERVED, 0), put64(SCR(0) + SCR_RESERVED, 0), put8(SCR(0) + SCR_REQUEST, 0);
    CHECK(sum() == before);
    at(960, 441), read_pad(16), game_takes();
    CHECK(rd64(CTL + CTL_ACTIVE) == NODE(2));
    /* a click on it: A for 80 ms and three presents, whatever the frame rate */
    win.pressed = HOS_MOUSE_LEFT, read_pad(16);
    CHECK(bits == BIT_A);
    read_pad(100), CHECK(bits == BIT_A);
    hos_present_count += 3, read_pad(16), CHECK(!bits);
    /* a click on another: A only once the focus is there */
    at(960, 340), win.pressed = HOS_MOUSE_LEFT, read_pad(16);
    CHECK(!bits && asked() == NODE(1));
    read_pad(16), CHECK(!bits);
    game_takes(), read_pad(16), CHECK(bits == BIT_A);
    hos_present_count += 9, read_pad(90), CHECK(!bits);
    /* and never when the game does not give it */
    at(960, 240), win.pressed = HOS_MOUSE_LEFT, read_pad(16);
    for (int i = 0; i < 40; i++) read_pad(16), CHECK(!bits);
    put64(CTL + CTL_RESERVED, 0);
    win.pressed = HOS_MOUSE_RIGHT, read_pad(16), CHECK(bits == BIT_B);
    hos_present_count += 9, read_pad(90), CHECK(!bits);
    win.pressed = HOS_MOUSE_MIDDLE, read_pad(16), CHECK(bits == BIT_Y);
    hos_present_count += 9, read_pad(90), CHECK(!bits);

    /* the wheel: a push a notch, up away from the player; the pointer at rest does not take the focus back */
    rest();
    at(960, 340), read_pad(16), game_takes(), read_pad(16);
    win.wheel = -2;
    int pushes = 0, was = 0;
    for (int i = 0; i < 30; i++) { read_pad(16); if (st[1] && !was) pushes++; was = st[1]; CHECK(st[1] <= 0 && !st[0] && !st[2] && !st[3]); }
    CHECK(pushes == 2);
    put64(CTL + CTL_ACTIVE, NODE(3)), read_pad(16);
    at(961, 341), read_pad(16), CHECK(!asked());
    at(975, 341), read_pad(16), CHECK(asked() == NODE(1));
    /* a tab turned: no focus for a moment, the pointer stays; then it goes */
    put64(CTL + CTL_ACTIVE, 0);
    CHECK(read_pad(100) == HOS_TOTK_MENU_POINTER && read_pad(100) == HOS_TOTK_MENU_POINTER);
    const int gone = gone_calls;
    CHECK(read_pad(400) == HOS_TOTK_MENU_NONE && gone_calls == gone + 1);

    /* not usable, hidden, a hidden parent */
    rest(), put32(BTN(2) + BTN_FLAGS, 0x20000), REFUSED();
    rest(), put8(PANE(2) + PANE_FLAG, 0), REFUSED();
    rest(), put8(PANE(8) + PANE_FLAG, 0), REFUSED();
    rest(), put8(PANE(2) + PANE_ALPHA, 0), REFUSED();
    /* broken objects */
    rest(), put64(SCR(0), H), REFUSED();                              /* a screen whose vtable is not in the image */
    rest(), put64(SCR(0) + SCR_MGR, H + 0x100), REFUSED();            /* of another manager */
    rest(), put8(SCR(0) + SCR_STATE, 1), REFUSED();                   /* not open */
    rest(), put64(NODE(0) + NODE_SCREEN, SCR(1)), REFUSED();          /* the focus on a node of another screen */
    rest(), put64(NODE(1) + NODE_SCREEN, SCR(1)), REFUSED();          /* such a node in the list */
    rest(), put64(NODE(1) + LINK, 0x123450), REFUSED();               /* a list that does not hold together */
    rest(), put64(NODE(1) + LINK + 8, 0x5000000000ull), REFUSED();    /* a link into nothing */
    rest(), put64(NODE(3) + LINK + 8, NODE(0) + LINK), REFUSED();     /* a ring that never comes back to the screen */
    rest(), put32(SCR(0) + SCR_NODE_LINK, 0x7fffffff), REFUSED();
    rest(), put64(BM + BM_SCREEN_MGR, 0), REFUSED();                  /* not this ScreenMgr's BoxCursorMgr */
    rest(), put64(BM_VT + 0x20, 0), REFUSED();                        /* without moveBoxCursor */
    rest(), put64(CTL, 0), REFUSED();
    rest(), put64(CTL + CTL_ACTIVE, 0x7ffffffffff8ull), REFUSED();
    rest(), put64(SCREEN_MGR, 0), REFUSED();
    rest(), put64(SM + SM_SCREENS, 0x7000000000ull), put64(SM + SM_BOX_MGR, 3), REFUSED();
    rest(), putf(PANE(2) + PANE_MTX + 0x1c, NAN), REFUSED();
    /* a controller's player, the row off, quick load */
    rest(), kbm = 0, CHECK(read_pad(16) == HOS_TOTK_MENU_NONE), REFUSED(), kbm = 1;
    rest(), set.menu_mouse = 0, REFUSED(), set.menu_mouse = 1;
    rest(), quickload = 1, REFUSED(), quickload = 0;
    rest(), used = 0, REFUSED(), used = 1;
    rest(), win.got = 2, REFUSED(), win.got = 1;                      /* the cursor hidden: its place is not one to point with */

    /* the dialogue choices' stale hit panes: the buttons' own layouts, the nearest centre */
    rest();
    for (int i = 0; i < N; i++) putf(PANE(i) + PANE_MTX + 0xc, 5000);
    at(960, 440), read_pad(16), CHECK(asked() == NODE(2));
    /* a screen drawn at half size in the right half of the picture, and one with y down */
    rest(), draw(DI(0), 1920, 1080, 0.5f, 0.5f, 0);
    at(1440, 490), read_pad(16), CHECK(asked() == NODE(2));
    rest(), draw(DI(0), 1920, 1080, 0.5f, 0.5f, 0.25f), putf(DI(0) + DI_PROJ + 20, -2.0f / 1080);
    at(1440, 355), read_pad(16), CHECK(asked() == NODE(2));
    /* the Options list: an option's name, left of its hit pane, is the option too; on no other screen */
    rest(), at(460, 440), read_pad(16), CHECK(!asked());
    rest(), memcpy(GP(NAME(0)), "SystemOption_00", 16);
    at(460, 440), read_pad(16), CHECK(asked() == NODE(2));
    rest(), memcpy(GP(NAME(0)), "SystemOption_00", 16);
    at(260, 440), read_pad(16), CHECK(!asked());
    /* the button pictures: the inventory's pages show the mouse's; those that tell the play's controls do not */
    rest(), memcpy(GP(NAME(0)), "Pouch_00", 9);
    put64(NAME(5), 0), memcpy(GP(NAME(5)), "PaPouchBtn_00", 14), put64(BLYT(0) + LYT_NAME, NAME(5));
    read_pad(16), CHECK(keys_are(1, 2, 32, 4));
    put64(CTL + CTL_ACTIVE, 0), read_pad(100), CHECK(keys_are(1, 2, 32, 4));   /* (a tab turning) */
    put64(CTL + CTL_ACTIVE, NODE(0)), memcpy(GP(NAME(5)), "PaCommonBtnThin_00", 19);
    read_pad(16), CHECK(keys_are('E', 16, 32, 1));
    rest(), memcpy(GP(NAME(0)), "SystemActionGuide_00", 21), read_pad(16), CHECK(keys_are('E', 16, 32, 1));
    rest(), CHECK(keys_are('E', 16, 32, 4)), kbm = 0, read_pad(16), CHECK(keys_are('E', 16, 32, 1)), kbm = 1;
    /* the inventory's tabs */
    char got[320];
    rest(), inventory(), read_pad(16);
    CHECK(turned(280, 80, 1, got) == 1 && !strcmp(got, "R") && tab_open == 1);
    CHECK(turned(440, 80, 1, got) == 2 && !strcmp(got, "RR") && tab_open == 3);
    CHECK(turned(200, 80, 1, got) == 3 && !strcmp(got, "LLL") && tab_open == 0);
    CHECK(turned(238, 80, 1, got) == 0 && turned(242, 80, 1, got) == 1 && tab_open == 1);   /* (no gap between two icons) */
    CHECK(turned(200, 80, 1, got) == 1 && tab_open == 0);
    CHECK(!turned(200, 80, 1, got) && !turned(1000, 80, 1, got));        /* the open tab; beside the row */
    CHECK(turned(500, 80, 1, got) == 1 && !strcmp(got, "R") && tab_open == 1);
    CHECK(turned(140, 80, 1, got) == 1 && !strcmp(got, "L") && tab_open == 0);
    CHECK(turned(440, 80, 0, got) == 2 && !strcmp(got, "RR"));           /* a game that turns none: once more, then no more */
    at(440, 80), win.pressed = HOS_MOUSE_LEFT, read_pad(16), CHECK(bits == BIT_R);
    win.pressed = HOS_MOUSE_RIGHT, read_pad(16), hos_present_count += 9, read_pad(90), tab_opens(1);
    for (int i = 0; i < 60; i++) hos_present_count++, read_pad(16), CHECK(!bits);   /* (another click while it turned: it stops) */
    put8(TPANE(7) + PANE_FLAG, 0), CHECK(!turned(280, 80, 1, got) || got[0] == 'A');   /* a tab the save does not have yet */
    rest(), inventory(), put64(TPANE(33) + PANE_CHILDREN + 8, 0x123450), at(280, 80), win.pressed = HOS_MOUSE_LEFT;
    read_pad(16), CHECK(!bits);                                         /* a row that does not hold together */
    /* a 21:9 picture in a 21:9 window */
    rest(), hos_aspect_ratio = 3440.0f / 1440, win.w = 3440, win.h = 1440;
    at(1720, 586), read_pad(16), CHECK(asked() == NODE(2));
    hos_aspect_ratio = 0, win.w = 1920, win.h = 1080;
    /* the input script's pointer, Windows' own left alone */
    rest(), script = 1, scr_in.has = 1, scr_in.x = 960, scr_in.y = 440, at(960, 340);
    const int calls = menu_calls;
    CHECK(read_pad(16) == HOS_TOTK_MENU_POINTER && asked() == NODE(2) && menu_calls == calls);
    game_takes(), scr_in.held = HOS_MOUSE_LEFT, read_pad(16), CHECK(bits == BIT_A);
    hos_present_count += 9, read_pad(90), read_pad(16), CHECK(!bits);   /* (held: one press) */
    scr_in.held = 0, script = 0, scr_in.has = 0;

    /* the map */
    rest();
    put8(SCR(0) + SCR_STATE, 0), put64(CTL + CTL_ACTIVE, 0);
    for (int i = 1; i < 4; i++) put8(SCR(i) + SCR_STATE, 2);
    read_pad(60), read_pad(400);
    CHECK(read_pad(60) == HOS_TOTK_MENU_MAP);
    CHECK(keys_are(1, 2, 32, 1));
    win.wheel = 1, read_pad(16), CHECK(st[3] == 32767 && !st[1]);
    int counts[2] = {1, 0};
    bits = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_MAP, counts, &bits), CHECK(bits == BIT_A && !counts[0]);
    counts[0] = 1, bits = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_NONE, counts, &bits), CHECK(!bits && !counts[0]);   /* closed under it */
    counts[0] = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_NONE, counts, &bits);
    counts[0] = counts[1] = 1, bits = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_NONE, counts, &bits), CHECK(!bits && counts[0] && counts[1]);
    bits = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_MAP, counts, &bits), CHECK(!bits && counts[0]);   /* a press of play stays play's */
    counts[0] = counts[1] = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_MAP, counts, &bits);
    counts[1] = 1, bits = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_MAP, counts, &bits), CHECK(bits == BIT_B && !counts[1]);
    counts[1] = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_MAP, counts, &bits);
    /* the dialogue box: its own row */
    rest();
    put8(SCR(0) + SCR_STATE, 0), put64(CTL + CTL_ACTIVE, 0), put8(SCR(4) + SCR_STATE, 2);
    read_pad(400), CHECK(read_pad(60) == HOS_TOTK_MENU_NONE);
    set.talk_mouse = 1, CHECK(read_pad(60) == HOS_TOTK_MENU_TALK);
    CHECK(keys_are('E', 16, 32, 1));   /* (a line can tell the play's controls) */
    counts[0] = 1, bits = 0, hos_totk_menu_clicks(HOS_TOTK_MENU_TALK, counts, &bits), CHECK(bits == BIT_B && !counts[0]);
    put8(SCR(4) + SCR_STATE, 0), CHECK(read_pad(60) == HOS_TOTK_MENU_TALK && read_pad(600) == HOS_TOTK_MENU_NONE);
    CHECK(strstr(logs, "menu mouse: ready") && strstr(logs, "SystemLoadList_00 has the focus: 4 entries") &&
          strstr(logs, "760    400   1160    480"));
    printf("PASS: the mouse in TotK's menus\n");
    return 0;
}
'''
OTHER_CODE = r'''
#define main unused_main
#include "test.c"
#undef main
int main(void) {   /* one word of the game's code differs: the whole file stays out */
    set.menu_mouse = 1;
    world();
    put32(MOVE_BOX_CURSOR + 0x54, 0xd503201f);
    REFUSED();
    CHECK(strstr(logs, "not the one expected"));
    return 0;
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="clang")
    p.add_argument("--source", type=Path, default=ROOT / "host" / "totk_menu.c")
    a = p.parse_args()
    if sys.platform != "win32":
        print("SKIP: the pointer comes from the Windows window")
        return
    with tempfile.TemporaryDirectory(prefix="totk-menu-") as tmp:
        tmp = Path(tmp)
        (tmp / "a64.h").write_text(A64, encoding="utf-8")
        (tmp / "test.c").write_text(HARNESS.replace("@SOURCE@", a.source.resolve().as_posix()), encoding="utf-8")
        (tmp / "other.c").write_text(OTHER_CODE, encoding="utf-8")
        for name in ("other", "test"):
            exe = tmp / f"{name}.exe"
            subprocess.run([a.cc, "-std=gnu11", "-O1", "-Wall", "-I", str(tmp), "-I", str(ROOT / "host"),
                            str(tmp / f"{name}.c"), "-o", str(exe)], check=True)
            env = dict(os.environ, HOS_TOTK_MENU_LOG="1")
            code = subprocess.run([str(exe)], timeout=60, env=env).returncode
            if code:
                sys.exit(code)


if __name__ == "__main__":
    main()
