/* (totk) The moments a DualSense's triggers follow in TotK (the row "DualSense triggers: bow and shield",
   totk_dualsense_triggers, off by default): R2 draws with the bow, L2 pushes back as the
   shield is raised and knocks as it takes a blow, and both are let go
   wherever Link is not being played. What the triggers then do is RenHDrum's trigger director's (host/rumble_renhdrum.c).

   The game's thread reads Link's action verbs (what each of the five action slots of his animation is doing) and the open
   screens at each read of the pad, and leaves the answer for the pads' thread. An answer that is not renewed counts as
   "let go": a game that stopped (a crash, a hang, a load, Pause in background, the text entry window) reads no pad.
   Nothing is written to the game, and nothing is read from it while no DualSense asks.

   Which verb means what, and the way to them, is from RenHDrum's reference port for TotK Recomp, runtime/totk_trigger.c in
   integrations/recomp-c/reference/totk-reference.patch @ v0.7.1 (github.com/trzz1214/RenHDrum), which its README gives
   under TotK Recomp's licence, MIT, Copyright (c) 2026 Valiantsin Dzerakh (LICENSE-MIT has the text). The addresses and
   offsets are the Switch 2 main 6fc84352's (docs/totk/branch-haptics39.md); `expect` holds the words that prove them, and
   with any other code Link is never found: both triggers stay let go. */
#include "hos.h"
#include <stdint.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../third_party/renhdrum/include/renhdrum.h"   /* (RENHDRUM_ITEM_*) */
#include "totk_menu.h"
#include "totk_triggers.h"
#ifndef LONGSHOT_ENV_H   /* (env_on: the switches' one rule) */
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* The variable with the player's root object, and the constant slot the game's code reads its address from */
#define PLAYER_ROOT 0x83bd8fa0ull
#define PLAYER_ROOT_SLOT 0x83aceb10ull
/* the root: a link to the player's unit and the id it must have (-1 no player); the unit: its actor, its id; the actor: its
   state (7 to 11: being made or let go), its components; the animation component's slots; a slot: its verb, and the one
   before where that is NO_VERB */
enum { ROOT_UNIT = 0x28, ROOT_ID = 0x30, UNIT_ACTOR = 0x40, UNIT_ID = 0x48, ACTOR_STATE = 0x24, ACTOR_COMPONENTS = 0x228,
       COMPONENTS_AS = 0x158, AS_SLOTS = 0x1f0, SLOT_VERB = 0x28, SLOT_VERB_BEFORE = 0x4c, NO_VERB = 0x11c };
static const struct { uint64_t at; uint32_t n, w[8]; } expect[] = {
    {0x80d1eedc, 1, {0x90016d88}},                         /* adrp x8, 0x83ace000 */
    {0x80d1eee4, 1, {0xf9458908}},                         /* ldr x8,[x8,#0xb10] */
    {0x80d1eef0, 1, {0xf940011a}},                         /* ldr x26,[x8] */
    {0x80d1eefc, 1, {0xb9403348}},                         /* ldr w8,[x26,#0x30] */
    {0x80d1ef08, 1, {0x3100051f}},                         /* cmn w8,#1 */
    {0x80d1ef18, 1, {0xf9401755}},                         /* ldr x21,[x26,#0x28] */
    {0x8003cba8, 6, {0xf940f92a, 0xb400014a, 0xb940294b, 0x7104717f, 0xb9404d4a, 0x1a8b014a}},
                                                           /* ldr x10,[x9,#0x1f0]; cbz; [x10,#0x28]; cmp #0x11c; [x10,#0x4c]; csel */
    {0x8003cc3c, 1, {0xf941092b}},                         /* ldr x11,[x9,#0x210]: the fifth slot */
};
enum { VERB_SCOPE = 52, VERB_PHOTO = 53, VERB_GUARD = 57, VERB_BOW_FULL = 58, VERB_BOW = 59, VERB_TALK = 88, VERB_LISTEN = 89,
       VERB_BLOCK_HEAVY = 151, VERB_BLOCK = 160, VERB_BLOCK_BREAK = 162, VERB_BOW_DRAWN = 205 };
#define BIT_ZL (1ull << 8)
#define BIT_ZR (1ull << 9)
#define STALE_NS 500000000LL    /* an answer this old: the game no longer reads the pad */
#define SETTLED_NS 500000000LL  /* L2 is set for the shield this long after play goes on: its motor is heard as it moves */
#define WANTED_NS 1000000000LL  /* the game is read this long after a DualSense last asked */

/* ---- what a state is (no game in it: tests/test_totk_triggers.py) ---- */
static int has(const int *v, int verb) {
    for (int i = 0; i < TOTK_VERBS; i++)
        if (v[i] == verb) return 1;
    return 0;
}
int totk_trigger_state(const int v[TOTK_VERBS], int found, int away) {
    if (!found || away || has(v, VERB_SCOPE) || has(v, VERB_PHOTO) || has(v, VERB_TALK) || has(v, VERB_LISTEN))
        return TOTK_TRIG_QUIET;
    if (has(v, VERB_BOW) || has(v, VERB_BOW_FULL) || has(v, VERB_BOW_DRAWN)) return TOTK_TRIG_BOW;
    return v[1] == VERB_GUARD ? TOTK_TRIG_GUARD : TOTK_TRIG_NONE;
}
static int blow(int verb) { return verb == VERB_BLOCK ? 85 : verb == VERB_BLOCK_HEAVY || verb == VERB_BLOCK_BREAK ? 100 : 0; }
int totk_trigger_block(int was, int is) { return blow(was) ? 0 : blow(is); }

/* ---- Link, read from the game ---- */
static int ok_at(uint64_t a, uint64_t n) { return a >= 0x10000 && !(a & 7) && hos_mem_region(a, n); }
static uint32_t rd32(uint64_t a) { uint32_t v; memcpy(&v, GP(a), 4); return v; }
static uint64_t rd64(uint64_t a) { uint64_t v; memcpy(&v, GP(a), 8); return v; }
static int object(uint64_t a, uint64_t n) { return ok_at(a, n) && hos_mem_region(rd64(a), 8) == 1; }   /* (its vtable in the image) */
static int proven(void) {
    static int ok = -1;
    if (ok >= 0) return ok;
    int good = 1;
    for (size_t i = 0; good && i < sizeof expect / sizeof *expect; i++) {
        good = hos_mem_region(expect[i].at, 4ull * expect[i].n) != 0;
        for (uint32_t k = 0; good && k < expect[i].n; k++) good = rd32(expect[i].at + 4ull * k) == expect[i].w[k];
    }
    good = good && ok_at(PLAYER_ROOT_SLOT, 8) && rd64(PLAYER_ROOT_SLOT) == PLAYER_ROOT;
    hos_log("dualsense triggers: %s", good ? "ready for the bow and the shield"
                                           : "the game's code is not the one expected: the triggers stay let go");
    return ok = good;
}
static int link_verbs(int v[TOTK_VERBS]) {
    for (int i = 0; i < TOTK_VERBS; i++) v[i] = -1;
    if (!proven() || !ok_at(PLAYER_ROOT, 8)) return 0;
    const uint64_t root = rd64(PLAYER_ROOT);
    if (!ok_at(root, ROOT_ID + 8)) return 0;
    const uint32_t id = rd32(root + ROOT_ID);
    const uint64_t unit = rd64(root + ROOT_UNIT);
    if (id == UINT32_MAX || !ok_at(unit, UNIT_ID + 8) || rd32(unit + UNIT_ID) != id) return 0;
    const uint64_t actor = rd64(unit + UNIT_ACTOR);
    if (!object(actor, ACTOR_COMPONENTS + 8)) return 0;
    const uint32_t state = rd32(actor + ACTOR_STATE);
    const uint64_t parts = rd64(actor + ACTOR_COMPONENTS);
    if ((state >= 7 && state <= 11) || !ok_at(parts, COMPONENTS_AS + 8)) return 0;
    const uint64_t as = rd64(parts + COMPONENTS_AS);
    if (!object(as, AS_SLOTS + 8 * TOTK_VERBS)) return 0;
    for (int i = 0; i < TOTK_VERBS; i++) {
        const uint64_t slot = rd64(as + AS_SLOTS + 8ull * (uint64_t)i);
        if (!ok_at(slot, SLOT_VERB_BEFORE + 4)) continue;
        v[i] = (int)rd32(slot + SLOT_VERB);
        if (v[i] == NO_VERB) v[i] = (int)rd32(slot + SLOT_VERB_BEFORE);
    }
    return 1;
}

/* ---- from the game's thread to the pads' ---- */
static SRWLOCK lock = SRWLOCK_INIT;
static struct { int64_t at, played; int state, knocks, knock; uint64_t buttons; } said = {0, 0, TOTK_TRIG_QUIET, 1, 0, 0};   /* (lock) */
static volatile int64_t wanted;

int hos_totk_trigger_log(void) {
    static int on = -1;
    if (on < 0) on = env_on("HOS_TOTK_TRIGGER_LOG");
    return on;
}
void hos_totk_trigger_depths(int depth[2]) {
    AcquireSRWLockShared(&lock);
    depth[0] = said.buttons & BIT_ZL ? 255 : 0, depth[1] = said.buttons & BIT_ZR ? 255 : 0;
    ReleaseSRWLockShared(&lock);
}
void hos_totk_triggers_read(int counts, uint64_t buttons) {
    const int64_t asked = __atomic_load_n(&wanted, __ATOMIC_RELAXED), now = hos_now_ns();
    if (!asked || now - asked > WANTED_NS || !hos_game_is_totk()) return;
    static const char *const names[] = {"let go", "play", "bow", "shield up"};
    int v[TOTK_VERBS];
    const int found = link_verbs(v), screen = hos_totk_menu_open();
    const int state = totk_trigger_state(v, found, !counts || screen);
    AcquireSRWLockExclusive(&lock);
    static int before = -1;   /* (the first verb at the last read) */
    const int knock = state == TOTK_TRIG_QUIET ? 0 : totk_trigger_block(before, v[0]), was = said.state;
    before = v[0];
    if (knock) said.knocks++, said.knock = knock;
    if (was == TOTK_TRIG_QUIET) said.played = now;   /* (since when Link is played) */
    said.at = now, said.state = state, said.buttons = buttons;
    ReleaseSRWLockExclusive(&lock);
    if (hos_totk_trigger_log() && (state != was || knock))
        hos_log("dualsense triggers: %s%s (verbs %d %d %d %d %d%s%s%s)", names[state], knock ? ", a blow on the shield" : "",
                v[0], v[1], v[2], v[3], v[4], found ? "" : ", no Link", screen ? ", a menu" : "",
                counts ? "" : ", the controls are not the game's");
}
int hos_totk_triggers(int64_t now, int paused, int strength, RhGame *game) {
    if (!hos_game_is_totk()) return 0;
    __atomic_store_n(&wanted, now, __ATOMIC_RELAXED);
    AcquireSRWLockShared(&lock);
    const int64_t at = said.at, played = said.played;
    const int state = said.state, knocks = said.knocks, knock = said.knock;
    ReleaseSRWLockShared(&lock);
    const int quiet = paused || !at || now - at > STALE_NS || state == TOTK_TRIG_QUIET;
    *game = (RhGame){.aware = 1, .quiet = quiet, .item = !quiet && state == TOTK_TRIG_BOW ? RENHDRUM_ITEM_BOW : RENHDRUM_ITEM_NONE,
                     .ammo = -1, .hits = game->hits, .mute = quiet, .knocks = knocks, .knock = knock, .strength = strength,
                     .shield = quiet ? 0 : state == TOTK_TRIG_GUARD ? 2 : now - played >= SETTLED_NS};   /* (the bow too: L2 stays set, or its motor runs each shot) */
    return 1;
}
