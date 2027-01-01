"""A DualSense's triggers in TotK: the bow and the shield (host/totk_triggers.c), and the bytes the pad is sent.

host/totk_triggers.c is compiled whole with a made-up game: a few pages of guest memory with the words it checks for, and
Link's five action verbs where the game keeps them. What it answers goes through host/rumble_renhdrum.c's own trigger code
(taken from the file) and RenHDrum's own trigger director (third_party/renhdrum, compiled here), as at a poll of the pads.

- which verbs are the bow, the shield, a blow on it, and which let the triggers go;
- a draw stiffens R2 with the pull, a release or a shot lets it go at once;
- L2 pushes back as the shield is raised and while it is up, is let go by a pull that raises none, and a blow is one short knock over it;
- both triggers are Off after every way out: a menu, dialogue, the map, the window behind, no Link, the game held in the
  background, the game that stopped reading its pad, the row turned off; and stay so with a trigger held and the pad
  vibrating;
- a Vibration strength below 100 % makes the same effects weaker, one above changes nothing;
- with the row off the bytes are those the vibration alone makes, as they were before the row;
- beside the motors (Vibration: Basic) each block says what the motors do too, or it would stop them, and turned off both let go once;
- code that is not the expected one, a broken object and a Link being made or let go: no Link, and nothing is read before a
  pad asks.

python -I -B tests/test_totk_triggers.py [--cc CC] [--rustc RUSTC]
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]
CRATE = ROOT / "third_party/renhdrum/src/lib.rs"

HOS = r'''
#ifndef HOS_H
#define HOS_H
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void *test_ptr(uint64_t a);
#define GP(a) test_ptr(a)
int hos_mem_region(uint64_t a, uint64_t n);
int hos_game_is_totk(void);
int64_t hos_now_ns(void);
void hos_log(const char *fmt, ...);
#endif
'''
WINDOWS = r'''
#ifndef WINDOWS_H
#define WINDOWS_H
typedef struct { int n; } SRWLOCK;
#define SRWLOCK_INIT {0}
static inline void AcquireSRWLockExclusive(SRWLOCK *l) { if (l->n++) abort(); }
static inline void ReleaseSRWLockExclusive(SRWLOCK *l) { l->n--; }
static inline void AcquireSRWLockShared(SRWLOCK *l) { if (l->n++) abort(); }
static inline void ReleaseSRWLockShared(SRWLOCK *l) { l->n--; }
#endif
'''
HARNESS = r'''
#include "@TRIGGERS@"
#include <stdbool.h>

/* ---- the made-up game ---- */
static struct { uint64_t page; uint8_t *mem; } pages[64];
static int npages, reads;
static uint8_t *page_of(uint64_t a, int make) {
    for (int i = 0; i < npages; i++) if (pages[i].page == a >> 16) return pages[i].mem;
    if (!make) return NULL;
    pages[npages].page = a >> 16, pages[npages].mem = calloc(1, 65536);
    return pages[npages++].mem;
}
void *test_ptr(uint64_t a) {
    uint8_t *m = page_of(a, 0);
    if (!m) { printf("FAIL: unmapped guest address %#llx touched\n", (unsigned long long)a); exit(1); }
    reads++;
    return m + (a & 0xffff);
}
int hos_mem_region(uint64_t a, uint64_t n) {
    if (!n || !page_of(a, 0) || !page_of(a + n - 1, 0)) return 0;
    return a >= 0x80020000ull && a < 0x83d00000ull ? 1 : 3;
}
static void put64(uint64_t a, uint64_t v) { memcpy(page_of(a, 1) + (a & 0xffff), &v, 8); }
static void put32(uint64_t a, uint32_t v) { memcpy(page_of(a, 1) + (a & 0xffff), &v, 4); }
static int64_t now = 5000000000LL;
static int totk = 1, screen;
int hos_game_is_totk(void) { return totk; }
int64_t hos_now_ns(void) { return now; }
int hos_totk_menu_open(void) { return screen; }
static char logs[1 << 16];
void hos_log(const char *fmt, ...) {
    const size_t at = strlen(logs);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(logs + at, sizeof logs - at - 2, fmt, ap);
    va_end(ap);
    strcat(logs, "\n");
}
static void failed(int line, const char *what) { printf("FAIL: line %d: %s\nlog:\n%s", line, what, logs); exit(1); }
#define CHECK(x) ((x) ? (void)0 : failed(__LINE__, #x))
#define VT 0x83a00000ull
#define H 0x1000000000ull
#define UNIT (H + 0x100)
#define ACTOR (H + 0x1000)
#define PARTS (H + 0x2000)
#define AS (H + 0x3000)
#define SLOT(i) (H + 0x4000 + 0x100 * (uint64_t)(i))
static void verbs(int a, int b, int c, int d, int e) {
    const int v[5] = {a, b, c, d, e};
    for (int i = 0; i < 5; i++) put32(SLOT(i) + 0x28, (uint32_t)v[i]);
}
static void game_make(int good) {
    for (size_t i = 0; i < sizeof expect / sizeof *expect; i++)
        for (uint32_t k = 0; k < expect[i].n; k++) put32(expect[i].at + 4 * k, expect[i].w[k]);
    if (!good) put32(expect[0].at, 0xd503201f);
    put64(PLAYER_ROOT_SLOT, PLAYER_ROOT), put64(PLAYER_ROOT, H), put64(VT, VT);
    put64(H + ROOT_UNIT, UNIT), put32(H + ROOT_ID, 77);
    put64(UNIT + UNIT_ACTOR, ACTOR), put32(UNIT + UNIT_ID, 77);
    put64(ACTOR, VT), put32(ACTOR + ACTOR_STATE, 5), put64(ACTOR + ACTOR_COMPONENTS, PARTS);
    put64(PARTS + COMPONENTS_AS, AS), put64(AS, VT);
    for (int i = 0; i < 5; i++) put64(AS + AS_SLOTS + 8 * (uint64_t)i, SLOT(i));
    verbs(1, 1, 1, 1, 1);
}

/* ---- host/rumble_renhdrum.c's trigger code, on RenHDrum's own ---- */
#define RH_EFFECTS 47
static SRWLOCK lk = SRWLOCK_INIT;
static float last[2][4] = {{0, 160, 0, 320}, {0, 160, 0, 320}};
static uint32_t fed[2];
static const struct {
    RenHdcTriTrigger *(*tri_trigger_create)(void);
    void (*tri_trigger_destroy)(RenHdcTriTrigger *);
    int32_t (*tri_trigger_update)(RenHdcTriTrigger *, uint32_t, uint8_t, float, float, float, float, bool, uint8_t *);
    void (*tri_trigger_note_action)(RenHdcTriTrigger *, uint32_t);
    int32_t (*hd_haptics_trigger_block)(int32_t, const uint8_t *, uint8_t *);
    RenHdcTriggerDirector *(*trigger_director_create)(void);
    void (*trigger_director_destroy)(RenHdcTriggerDirector *);
    void (*trigger_director_intent)(RenHdcTriggerDirector *, uint8_t, uint8_t, float, uint32_t);
    void (*trigger_director_item)(RenHdcTriggerDirector *, uint8_t, uint8_t);
    void (*trigger_director_pull)(RenHdcTriggerDirector *, uint8_t, float, uint32_t);
    void (*trigger_director_ammo)(RenHdcTriggerDirector *, uint8_t, int32_t);
    void (*trigger_director_game_rumble)(RenHdcTriggerDirector *, float, uint32_t);
    int32_t (*trigger_director_tick)(RenHdcTriggerDirector *, uint8_t, uint32_t, uint8_t *);
} rh = {renhdrum_tri_trigger_create, renhdrum_tri_trigger_destroy, renhdrum_tri_trigger_update,
        renhdrum_tri_trigger_note_action, renhdrum_hd_haptics_trigger_block, renhdrum_trigger_director_create,
        renhdrum_trigger_director_destroy, renhdrum_trigger_director_intent, renhdrum_trigger_director_item,
        renhdrum_trigger_director_pull, renhdrum_trigger_director_ammo, renhdrum_trigger_director_game_rumble,
        renhdrum_trigger_director_tick};
@AIM@
#define RH_DS 4
typedef struct { void *pad; RenHdcTriTrigger *tri[2]; uint32_t seen[2]; Aim aim; uint8_t state[RH_EFFECTS]; } Link;
static uint8_t got[64][RH_EFFECTS];   /* (what send_effects was given) */
static int ngot;
static void send_effects(void *pad, const uint8_t block[RH_EFFECTS]) { if (pad && ngot < 64) memcpy(got[ngot++], block, RH_EFFECTS); }
int rh_load(void) { return 1; }
@CODE@

/* ---- a pad and its polls ---- */
static Link wire, wireless;
static uint8_t on_pad[2][11];   /* what the wired pad's L2 and R2 were last told */
static int row = 1, strength = 100, paused, counts = 1, stopped, lt, rt;
static uint32_t told;           /* (a sum of all that was sent) */
static void pad_new(void) {
    for (int k = 0; k < 2; k++) {
        Link *l = k ? &wireless : &wire;
        aim_drop(&l->aim), tri_pair(l->tri, 0), memset(l, 0, sizeof *l), tri_pair(l->tri, 1);
    }
    memset(on_pad, 0, sizeof on_pad), on_pad[0][0] = on_pad[1][0] = 5, told = 2166136261u;
}
static void one_poll(void) {
    uint8_t send[4][RH_EFFECTS];
    if (!stopped) hos_totk_triggers_read(counts, (lt ? BIT_ZL : 0) | (rt ? BIT_ZR : 0));
    for (int k = 0; k < 2; k++) {
        RhGame aim = {1, 1, RENHDRUM_ITEM_NONE, -1, 0};   /* (as host/pad_sdl.c has it in TotK) */
        if (row) hos_totk_triggers(now, paused, strength, &aim);
        const int n = triggers_next(k ? &wireless : &wire, !k, now, lt, rt, 0, &aim, send);
        CHECK(!k || !n);
        for (int i = 0; i < n; i++) {
            const int r2 = (send[i][0] & 4) != 0;
            memcpy(on_pad[r2], send[i] + (r2 ? 10 : 21), 11);
            for (int b = 0; b < RH_EFFECTS; b++) told = (told ^ send[i][b]) * 16777619u;
        }
    }
    /* (Bluetooth's report carries the same two effects) */
    if (wireless.state[0] & 4) CHECK(!memcmp(on_pad[1], wireless.state + 10, 11));
    if (wireless.state[0] & 8) CHECK(!memcmp(on_pad[0], wireless.state + 21, 11));
}
static void polls(int ms) { for (int t = 0; t < ms; t += 8) one_poll(), now += 8000000; }
static void rumble(float a) { for (int s = 0; s < 2; s++) last[s][0] = last[s][2] = a, fed[s]++; }
static void shaking(int ms) { for (int t = 0; t < ms; t += 16) rumble(t / 16 % 6 < 3 ? 0.9f : 0.1f), polls(16); }
static int off(int side) {
    static const uint8_t none[11] = {5};
    return !memcmp(on_pad[side], none, 11);
}
static int zone(int side, int z) {   /* 0 to 8: how hard this tenth of the pull pushes back */
    const uint8_t *e = on_pad[side];
    const uint32_t v = (uint32_t)e[3] | (uint32_t)e[4] << 8 | (uint32_t)e[5] << 16 | (uint32_t)e[6] << 24;
    CHECK(e[0] == 0x21);
    return (e[1] | e[2] << 8) >> z & 1 ? (int)(v >> 3 * z & 7) + 1 : 0;
}
static int pushing(void) {   /* (the shield's: the lightest there is) */
    return on_pad[0][0] == 0x21 && !zone(0, 0) && zone(0, 1) == 1 && zone(0, 9) == 1;
}
static void drawn(void) {   /* a bow at full draw */
    verbs(1, 59, 1, 1, 1), rt = 255, lt = 0, polls(300);
    CHECK(!off(1) && zone(1, 9) > 0 && pushing());
}
static void in_play(void) { verbs(1, 1, 1, 1, 1), screen = paused = stopped = lt = rt = 0, counts = row = 1, rumble(0), polls(600); CHECK(pushing() && off(1)); }
static void stays_off(const char *what) {   /* held and shaken, both triggers stay let go */
    lt = rt = 255, shaking(800);
    if (!off(0) || !off(1)) printf("FAIL: %s: a trigger is not let go\n", what), exit(1);
}

int main(int argc, char **argv) {
    (void)argv;
    int v[5] = {1, 1, 1, 1, 1};
    CHECK(totk_trigger_state(v, 1, 0) == TOTK_TRIG_NONE && totk_trigger_state(v, 0, 0) == TOTK_TRIG_QUIET && totk_trigger_state(v, 1, 1) == TOTK_TRIG_QUIET);
    for (int i = 0; i < 5; i++) {
        static const int bow[] = {58, 59, 205}, quiet[] = {52, 53, 88, 89};
        for (int k = 0; k < 3; k++) v[i] = bow[k], CHECK(totk_trigger_state(v, 1, 0) == TOTK_TRIG_BOW), CHECK(totk_trigger_state(v, 1, 1) == TOTK_TRIG_QUIET);
        for (int k = 0; k < 4; k++) v[i] = quiet[k], CHECK(totk_trigger_state(v, 1, 0) == TOTK_TRIG_QUIET);
        v[i] = 57, CHECK(totk_trigger_state(v, 1, 0) == (i == 1 ? TOTK_TRIG_GUARD : TOTK_TRIG_NONE)), v[i] = 1;
    }
    CHECK(totk_trigger_block(1, 160) == 85 && totk_trigger_block(1, 151) == 100 && totk_trigger_block(1, 162) == 100);
    CHECK(!totk_trigger_block(160, 160) && !totk_trigger_block(160, 151) && !totk_trigger_block(160, 1) && !totk_trigger_block(1, 57));

    if (argc > 1) {   /* (another build's code: Link is never found) */
        game_make(0), pad_new(), verbs(1, 59, 1, 1, 1), rt = 255, polls(500);
        CHECK(off(1) && strstr(logs, "not the one expected"));
        return 0;
    }
    game_make(1), pad_new();
    /* nothing is read from the game before a DualSense asks */
    hos_totk_triggers_read(1, 0), CHECK(!reads);

    /* the bow: stiffer with the pull, let go at once */
    in_play(), CHECK(strstr(logs, "ready for the bow"));
    drawn();
    const int full = zone(1, 9);
    CHECK(full == 7 && zone(1, 0) == 0 && zone(1, 5) > 0 && zone(1, 5) < full);
    rt = 90, polls(100);
    const int half = zone(1, 9);
    CHECK(half > 0 && half < full);
    rt = 0, polls(16), CHECK(off(1));
    in_play(), rt = 255, polls(400), CHECK(off(1));   /* ZR without a bow */
    drawn(), verbs(1, 1, 1, 1, 1), polls(120), CHECK(off(1));   /* the shot, ZR still down */
    drawn(), verbs(1, 0x11c, 1, 1, 1), put32(SLOT(1) + 0x4c, 59), polls(200), CHECK(!off(1));   /* (the verb before an invalid one) */

    /* the shield: L2 pushes back before the pull and while it is up, and is let go if the pull raises none */
    in_play(), lt = 255, polls(200), CHECK(pushing()), polls(100), CHECK(off(0)), lt = 0, polls(16), CHECK(pushing());
    /* one push of 50 ms a blow over it, harder for a heavy one */
    in_play(), lt = 255, polls(100), verbs(1, 57, 1, 1, 1), polls(400), CHECK(pushing() && off(1));
    verbs(160, 57, 1, 1, 1), polls(16);
    const int push = zone(0, 0);
    CHECK(push > 5 && zone(0, 9) == push && off(1));
    polls(80), CHECK(pushing());
    polls(400), CHECK(pushing());                                   /* (the same blow is one push) */
    verbs(1, 57, 1, 1, 1), polls(100), verbs(151, 57, 1, 1, 1), polls(16), CHECK(zone(0, 0) == 8 && push < 8);
    polls(80), CHECK(pushing());

    /* every way out, from a bow at full draw and a blow just taken; and it comes back after */
    enum { MENU, FOCUS, PAUSED, STOPPED, NO_LINK, TALK, SCOPE, CHANGING, OFF, WAYS };
    static const char *const ways[] = {"a menu", "the window behind", "held in the background", "the game stopped", "no Link",
                                       "dialogue", "the scope", "Link let go", "the row off"};
    for (int w = 0; w < WAYS; w++) for (int blow = 0; blow < 2; blow++) {
        in_play(), drawn();
        if (blow) verbs(1, 57, 1, 1, 1), lt = 255, polls(200), verbs(162, 57, 1, 1, 1), polls(8), CHECK(!off(0));
        if (w == MENU) screen = 1;
        if (w == FOCUS) counts = 0;
        if (w == PAUSED) paused = 1;
        if (w == STOPPED) stopped = 1;
        if (w == NO_LINK) put32(H + ROOT_ID, UINT32_MAX);
        if (w == TALK) verbs(1, 88, 1, 1, 1);
        if (w == SCOPE) verbs(52, 59, 1, 1, 1);
        if (w == CHANGING) put32(ACTOR + ACTOR_STATE, 7);
        if (w == OFF) row = 0;
        polls(w == STOPPED ? 520 : 16);
        if (!off(0) || !off(1)) printf("FAIL: %s: not let go\n", ways[w]), exit(1);
        if (w != OFF) stays_off(ways[w]);
        put32(H + ROOT_ID, 77), put32(ACTOR + ACTOR_STATE, 5);
        in_play(), drawn();
    }
    /* a blow while a menu is open is not given back when it closes; nor the ones before the row was turned on */
    in_play(), screen = 1, polls(100), verbs(162, 1, 1, 1, 1), polls(100), screen = 0, polls(400), CHECK(off(0)), polls(200), CHECK(pushing());
    /* menus that open and close quickly: L2's motor is not moved; Link standing still, no verb in any slot, is play */
    in_play(), screen = 1, polls(16);
    for (int i = 0; i < 12; i++) screen = i & 1, polls(300), CHECK(off(0) && off(1));
    in_play(), verbs(0, 0, 0, -1, -1), polls(600), CHECK(pushing());
    in_play(), row = 0, polls(200), CHECK(off(0)), row = 1, polls(16), CHECK(pushing());

    /* a broken game: no Link */
    put64(ACTOR, H), verbs(1, 59, 1, 1, 1), rt = 255, polls(200), CHECK(off(1));
    put64(ACTOR, VT), in_play(), put32(UNIT + UNIT_ID, 78), verbs(1, 59, 1, 1, 1), rt = 255, polls(200), CHECK(off(1));
    put32(UNIT + UNIT_ID, 77), put64(PARTS + COMPONENTS_AS, 0xdead0000beef0000ull), polls(200), CHECK(off(1));
    put64(PARTS + COMPONENTS_AS, AS);

    /* the strength: weaker below 100 %, the same above */
    in_play(), strength = 50, drawn(), CHECK(zone(1, 9) == 3);
    in_play(), verbs(151, 57, 1, 1, 1), polls(16), CHECK(zone(0, 0) == 4);
    in_play(), strength = 25, drawn(), CHECK(zone(1, 9) == 1);
    in_play(), strength = 200, drawn(), CHECK(zone(1, 9) == 7), strength = 100;
    uint8_t weapon[11] = {0x25, 0x28, 0, 5}, none[11] = {5};
    effect_soften(weapon, 50), CHECK(weapon[3] == 2 && weapon[1] == 0x28), effect_soften(none, 50), CHECK(none[0] == 5);

    /* the row off: the vibration's kicks alone, whatever Link does and whatever is open */
    uint32_t sums[3];
    for (int k = 0; k < 3; k++) {
        in_play(), row = 0, polls(2000), pad_new();
        now = (now / 1000000000LL + 10) * 1000000000LL;
        if (k == 1) verbs(160, 59, 1, 1, 1), screen = 1, counts = 0;
        if (k == 2) totk = 0;
        lt = rt = 255, polls(100), shaking(1200);
        sums[k] = told, totk = 1;
    }
    CHECK(sums[0] != 2166136261u && sums[0] == sums[1] && sums[0] == sums[2]);

    /* beside the motors: the bow stiffens R2, and no block stops a motor; with the motors still, no block touches them */
    for (int spin = 0; spin < 2; spin++) {
        static int a_pad;
        const uint16_t low = spin ? 0x4000 : 0x00ff, high = spin ? 0x8000 : 0;
        in_play(), verbs(1, 59, 1, 1, 1), rt = 255, ngot = 0;
        for (int t = 0; t < 40; t++, now += 8000000) {
            RhGame aim = {1, 1, RENHDRUM_ITEM_NONE, -1, 0};
            hos_totk_triggers_read(1, BIT_ZR);
            rh_ds_triggers_motors(&a_pad, hos_totk_triggers(now, 0, 100, &aim), now, 0, 255, 0, &aim, low, high);
        }
        int stiff = 0;
        CHECK(ngot > 0);
        for (int i = 0; i <= ngot; i++) {
            if (i == ngot) {   /* (turned off: both let go, once) */
                if (stiff < 0) break;
                CHECK(stiff > 0), stiff = -1, ngot = i = 0;
                rh_ds_triggers_motors(&a_pad, 0, now, 0, 255, 0, NULL, low, high), CHECK(ngot == 2 && got[0][21] == 5 && got[1][10] == 5);
                rh_ds_triggers_motors(&a_pad, 0, now, 0, 255, 0, NULL, low, high), CHECK(ngot == 2);
            }
            if (stiff >= 0) stiff += got[i][0] & 4 && got[i][10] == 0x21;
            if (spin) CHECK((got[i][0] & 3) == 2 && got[i][38] == 4 && got[i][2] == 0x80 && got[i][3] == 0x40);
            else CHECK(!(got[i][0] & 3) && !got[i][38] && !got[i][2] && !got[i][3]);
        }
    }
    puts("PASS: the bow, the shield and every way out, in the bytes a DualSense gets");
    return 0;
}
'''
OPUS = "opus_encoder_get_size opus_encoder_init opus_encoder_ctl opus_encode_float"


def between(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at)]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--cc", default=os.environ.get("CC") or shutil.which("clang") or shutil.which("gcc"))
    p.add_argument("--rustc", default=shutil.which("rustc"))
    a = p.parse_args()
    if not a.cc or not a.rustc:
        print("SKIP: no C compiler" if not a.cc else "SKIP: no rustc for RenHDrum's trigger director")
        return 0
    host = (ROOT / "host/rumble_renhdrum.c").read_text(encoding="utf-8")
    aim = between(host, "typedef struct {\n    RenHdcTriggerDirector *d;", "/* a DualSense whose voice coils play")
    code = (between(host, "static void tri_pair(", "static void bt_state_off(")
            + between(host, "/* A trigger effect at a share of its strength", "void rh_ds_triggers(void *pad")
            + between(host, "static Link plain[RH_DS];", "void rh_ds_triggers_said("))
    source = HARNESS.replace("@TRIGGERS@", "totk_triggers.c").replace("@AIM@", aim).replace("@CODE@", code)
    with tempfile.TemporaryDirectory(prefix="totk-triggers-") as tmp:
        tmp = Path(tmp)
        for name, text in (("hos.h", HOS), ("windows.h", WINDOWS), ("test.c", source)):
            (tmp / name).write_text(text, encoding="utf-8")
        (tmp / "opus.c").write_text("".join(f"int {f}(void) {{ return 0; }}\n" for f in OPUS.split()), encoding="utf-8")
        # (host/totk_triggers.c names its own folder's "hos.h": the made-up one stands for it)
        text = (ROOT / "host/totk_triggers.c").read_text(encoding="utf-8")
        text = text.replace('"../', f'"{ROOT.as_posix()}/').replace('"totk_menu.h"', f'"{ROOT.as_posix()}/host/totk_menu.h"')
        text = text.replace('"totk_triggers.h"', f'"{ROOT.as_posix()}/host/totk_triggers.h"')
        (tmp / "totk_triggers.c").write_text(text, encoding="utf-8")
        target = subprocess.run([a.cc, "-dumpmachine"], capture_output=True, text=True, check=True).stdout.strip()
        triple = [] if "linux" in target else ["--target", "x86_64-pc-windows-gnullvm"]
        lib = tmp / "librenhdrum.a"
        built = subprocess.run([a.rustc, "--edition", "2021", "--crate-type", "staticlib", "--crate-name", "renhdrum", "-O", "-Awarnings",
                                "-Cpanic=abort", *triple, "-o", str(lib), str(CRATE)], cwd=tmp)
        if built.returncode:
            return 1
        exe = tmp / "test.exe"
        libs = ["-lpthread", "-ldl", "-lm"] if "linux" in target else ["-lws2_32", "-luserenv", "-lntdll", "-lbcrypt", "-ladvapi32"]
        subprocess.run([a.cc, "-std=gnu11", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-I", str(tmp),
                        "-include", str(ROOT / "third_party/renhdrum/include/renhdrum.h"), str(tmp / "test.c"), str(tmp / "opus.c"),
                        str(lib), *libs, "-o", str(exe)], check=True)
        for args in ([], ["other"]):
            run = subprocess.run([str(exe), *args], timeout=60, capture_output=True, text=True)
            print(run.stdout, end="")
            if run.returncode:
                print(f"exit {run.returncode} {run.stderr[-400:]}")
                return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
