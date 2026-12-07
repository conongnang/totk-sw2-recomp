/* (totk) TotK's object pick under the screen's centre: a target the game would fault on dropped (fix/camcrash, issue #4).

   Each frame the game draws the objects under the centre of the view into a small integer render target, each pixel
   the address of the object's pick record (64 bits in four 16-bit channels), and reads one pixel back on the CPU
   frames later (f_8044d094: the texel at (0, 0) packed as R << 48 | G << 32 | B << 16 | A into the view's entry
   +0x1750). The graphics manager hands that address to whoever registered for the pick (f_806d67a8, the entry copied
   to [manager+0xcc0]+0x8): the Purah Pad's camera (f_821ffa9c, its object +0x218) and two more readers (f_820af5dc,
   f_820bd4f8). Each loads the record's first word, a tagged pointer: bit 0 clear is an actor, which the camera links
   (f_8018d6ac: the actor's +0x10, +0x24, +0x1a8, the link record's +0x40..+0x57 written) and asks for its component
   (+0x228, then +0x1c8 and its +0x20); bit 0 set is another kind of object that only serves as a key. The record is
   read back frames after it was drawn, and by then it can be freed and its memory reused: issue #4 crashed on
   ModuleSystemWorker3 as the camera opened after 36 minutes of play, reading guest 0x3c10, the record's first word
   0x3c00 (a half float 1.0) taken for an actor.

   TotK Recomp met the same class at the abilities' pick (Ultrahand, Recall: runtime/ov_ability.c, patch set
   ability_guard, "the random crash reading 0xffffffffffffffff during an ability pick"; MIT, Copyright (c) 2026
   Valiantsin Dzerakh, after UltraTears' ability target guard) and checks the target where the game loads it. The same
   here at the three loads of the pick's record (sites totk.pickTargetCamera, totk.pickTargetB, totk.pickTargetC,
   `replace` of the `ldr`): a target is dropped (the load gives 0, which each reader skips as an empty pick, for that
   frame) only where the game's own code would fault on it: the record not mapped, the actor not mapped over the fields
   the camera reads, the link record the game writes not mapped or in the image, the component or its object not
   mapped. Any other word goes on exactly as the game reads it; a null or tagged word goes back unchanged.

   HOS_TOTK_PICK_GUARD=0: the game's loads as shipped. HOS_TOTK_PICK_LOG=1: a line for each target the camera reads that
   differs from the one before it (the record, its word), to see a bad one coming in a player's log. */
#include "hos.h"
#include <stdint.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

enum { PICK_ACTOR_SPAN = 0x230 };   /* (the actor's fields the camera and its callees read: +0x10 .. +0x22f) */
enum { PICK_IMAGE = 1 };            /* (hos_mem_region's class of the image: its code and read-only data are there) */

static uint64_t pick_u64(uint64_t a) { uint64_t v; memcpy(&v, GP(a), 8); return v; }
static uint32_t pick_u32(uint64_t a) { uint32_t v; memcpy(&v, GP(a), 4); return v; }

/* NULL when the game's code can follow the actor without a fault, else what would fault */
static const char *pick_actor_faults(uint64_t actor) {
    if (!hos_mem_region(actor, PICK_ACTOR_SPAN)) return "actor not mapped";
    /* f_8018d6ac follows a non-null link record unless the actor's state word +0x24 is 7..11: it stores the record,
       updates +0x50 atomically and later compares +0x40 and +0x48 (TotK Recomp's main+0x155ec, the same function) */
    const uint64_t link = pick_u64(actor + 0x1a8);
    if (link && pick_u32(actor + 0x24) - 7 >= 5) {
        const int cls = hos_mem_region(link + 0x40, 0x18);
        if (!cls) return "link record not mapped";
        if (cls == PICK_IMAGE) return "link record in the image";   /* (heap memory, not the image, for a live one) */
    }
    /* f_80268754: the component +0x228, its +0x1c8, whose +0x20 the camera reads next */
    const uint64_t comp = pick_u64(actor + 0x228);
    if (!comp) return NULL;
    if (!hos_mem_region(comp + 0x1c8, 8)) return "component not mapped";
    const uint64_t obj = pick_u64(comp + 0x1c8);
    if (obj && !hos_mem_region(obj + 0x20, 4)) return "component's object not mapped";
    return NULL;
}

static int pick_guard_on(void) {
    static int on = -1;
    if (on < 0) {
        on = hos_game_is_totk() && env_on_or("HOS_TOTK_PICK_GUARD", 1);
        if (hos_game_is_totk())
            hos_log("totk: the object pick's target is %s", on ? "checked where the game loads it"
                                                              : "loaded as shipped (HOS_TOTK_PICK_GUARD=0)");
    }
    return on;
}

/* The word the game loads from the pick record `record` (its first word), or 0 for a target it would fault on.
   `who` names the reader for the log. */
static uint64_t pick_target(uint64_t record, const char *who) {
    static uint64_t dropped, checked;
    const char *why = NULL;
    uint64_t word = 0;
    if (!hos_mem_region(record, 8)) why = "record not mapped";
    else if ((word = pick_u64(record)) && !(word & 1)) why = pick_actor_faults(word);
    if (why) {
        const uint64_t n = __atomic_add_fetch(&dropped, 1, __ATOMIC_RELAXED);
        if (n <= 20 || !(n & (n - 1)))
            hos_log("totk: pick target dropped at the %s, the game would fault on it (%s): record %#llx word %#llx; %llu "
                    "dropped", who, why, (unsigned long long)record, (unsigned long long)word, (unsigned long long)n);
        return 0;
    }
    if (word && !(word & 1) && __atomic_add_fetch(&checked, 1, __ATOMIC_RELAXED) == 1)
        hos_log("totk: pick: first target checked at the %s (HOS_TOTK_PICK_GUARD=0: no check)", who);
    return word;
}

/* (the site totk.pickTargetCamera, f_821ffa9c at `ldr x20, [x9]`: x9 the pick record, x20 its word) The Purah Pad
   camera's target, the load of issue #4's crash. A worker's site. */
int hos_site_totk_pick_camera(Ctx *c) {
    if (!pick_guard_on()) {
        c->x[20] = pick_u64(c->x[9]);
        return 0;
    }
    static int log = -1;
    static uint64_t last_record, last_word;
    if (log < 0) log = env_on_or("HOS_TOTK_PICK_LOG", 0);
    c->x[20] = pick_target(c->x[9], "camera");
    if (log && (c->x[9] != last_record || c->x[20] != last_word)) {
        last_record = c->x[9], last_word = c->x[20];
        hos_log("totk: pick: the camera's target: record %#llx word %#llx", (unsigned long long)last_record,
                (unsigned long long)last_word);
    }
    return 0;
}

/* (the site totk.pickTargetB, f_820af5dc at `ldr x0, [x8]`: x8 the pick record, x0 its word) A worker's site */
int hos_site_totk_pick_b(Ctx *c) {
    c->x[0] = pick_guard_on() ? pick_target(c->x[8], "second reader") : pick_u64(c->x[8]);
    return 0;
}

/* (the site totk.pickTargetC, f_820bd4f8 at `ldr x20, [x8]`: x8 the pick record, x20 its word) A worker's site */
int hos_site_totk_pick_c(Ctx *c) {
    c->x[20] = pick_guard_on() ? pick_target(c->x[8], "third reader") : pick_u64(c->x[8]);
    return 0;
}
