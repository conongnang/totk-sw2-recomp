/* (totk) Crashes TotK Recomp guards on Switch 1, guarded where the Switch 2 build has the same code.

   Ported from TotK Recomp (github.com/valentderah/totk-pc-recomp; MIT, Copyright (c) 2026 Valiantsin Dzerakh): its
   patch sets optref, ability (runtime/ov_ability.c, after UltraTears' ability target guard) and report (after
   Weeping of the Empire's reportguard, MIT) in recomp/patches-v143.txt; the checks written anew for this host.

   The ability's target (site totk.abilityTarget, f_81c69a2c+0x90; Switch 1 1.4.3 main+0x1bd0138+0x8c, the same code
   and offsets). While Recall or Ultrahand picks its target the function loads the result holder from its owner
   (`ldr x8, [x19, #0x6b0]`), tests it only for null, loads the target actor from it (`ldr x21, [x8]`), links the actor
   (f_8018d6ac: the actor's +0x10, +0x24, +0x1a8; the link record's +0x40..+0x57 written), reads [[actor+0x228]+0xb0]
   (f_80aeeabc) and takes a reference on that (f_8026d5b0: a `cas` on its +0x90). Players' crash reports on Switch 1
   show the holder all ones after minutes to hours of play (TotK Recomp #1005; MacNativeGames saw 0xffff0000ffffffff at
   a save load), or a holder that is reused memory, whose actor points anywhere: the game crashes reading
   0xffffffffffffffff. TotK Recomp guards the null test (optref) and the actor load (ability) with two patches; here the
   load itself is a `replace` site, which covers both: the holder all ones is the load that faults. x21 gets the
   holder's first word, or 0 where the game's own code would fault on the holder, the actor, the link record, the
   component or the reference word, which the game's `cbz x21` right after skips for this frame as an empty pick.
   Every other word goes on exactly as read; a null or tagged (bit 0) word unchanged (the game skips those itself).
   Only an ability's pick reaches it.

   The model scene's report handle (site totk.reportHandle, f_8049a2dc+0x34c, in gsys::ModelScene::calcGPU_'s inlined
   per-object loop; Switch 1 1.4.3 main+0xa22c8, the loop 0xa22bc..0xa234c, the same instructions). The loop loads the
   object's report handle h (`ldrsh x1, [x16, x15, lsl #1]`: int16 at obj+0x98 + 2 * side), exits for -1 only, reads row
   2h+1 and then u32 n from row 2h, and follows n to row 2n with no bound (Weeping of the Empire's crash, their #52 and
   #73 while using Ultrahand and aiming: n the float 0.05, a read 32 GB past the rows). n indexes a row pair as h does,
   so a valid one is below 0x8000. For a handle below -1, or an n of 0x8000 or more, or a row 2h not mapped, the
   callback resets the object's handle to -1 (0xffff, what the game itself stores after every use, at 0x8049a6a0) and
   gives x1 = -1, so the game's own `cmn x1, #1; b.eq` takes its next-object path; the object's coverage is 0 this frame
   (the game's `str wzr, [x14, #0x9c]` right after the load) and the game asks for a new report, as TotK Recomp's patch
   does by branching to that reset. Row 2h is the same memory the game reads at 0x8049a66c: nothing between writes it.

   The charged attack's empty hit list (site totk.hitListEmpty, f_82a039c0+0x3c4, a `jump`; Switch 1 1.4.3
   main+0x2906de0, TotK Recomp's set realtime at main+0x2906d98 and main+0x2906dc0, project-snail's f3efc58; the same
   code here). A weapon's hit pass gathers this frame's hits into a list on the stack (count at [sp], items at
   [sp+8]) from a pool of 10 records; one charged spear swing above 60 fps fills the pool, the inserts fail and the list
   stays empty. Both loops over it skip an empty list with `cbz w8` to the code that reads the list's first item
   (`ldr x8, [x21]`) and hands it to the hit handler before the game's own count check right after: with an empty list
   that item is stale stack data, and TotK Recomp faulted in the handler reading 0x100000000a. The site is before that
   read; with the count 0 it jumps to the game's count check (`ldrsw x8, [sp]; cbz w8`), which leaves the hit pass as
   for no hits. A list with hits goes on unchanged.

   A destructible actor with every piece broken (site totk.brokenVariant, f_809a6bbc+0x94, a `jump`; Switch 1 1.4.3
   main+0x96b4c4, TotK Recomp's set destruct, 958defb9, its #2056, #1586, #705, #1187 and #589: five players whose game
   crashed reading address 0 while a save loaded or near New Serenne Stable, Ren-iz Shrine, Lookout Landing and Hateno;
   #589's save crashes on a console too; the same code here). The setup asks the actor's model group for its first enabled
   variant (`blr` of vtable+0x20) and reads its type (`ldr w8, [x0]`) with no test. The breaking turned each broken
   piece's variant off, so with none left the answer is null. The site is before that read; with x0 null it jumps to
   where the four null tests before it in the same function go (+0xd4). What is skipped is the store of the type into the
   table at [[x19+0x48]+0x118], which keeps the value it had; the group's lock is let go before the call.

   HOS_TOTK_GUARDS=0: the four sites as shipped. A dropped target, a reset handle, a skipped empty hit list or a missing
   variant is logged (the first 20, then powers of two), and each site's first reach. HOS_TOTK_GUARDS_POISON=<n> (a diagnostic):
   once, from the ability and report sites' n-th reach, the value of the crash each guards is planted (below), to show
   the guard catch it in a run. */
#include "hos.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

enum { GUARD_ACTOR_SPAN = 0x230 };   /* (the actor's fields the function and its callees read: +0x10 .. +0x22f) */
enum { GUARD_IMAGE = 1 };            /* (hos_mem_region's class of the image: its code and read-only data are there) */

static uint64_t guard_u64(uint64_t a) { uint64_t v; memcpy(&v, GP(a), 8); return v; }
static uint32_t guard_u32(uint64_t a) { uint32_t v; memcpy(&v, GP(a), 4); return v; }
static int16_t guard_i16(uint64_t a) { int16_t v; memcpy(&v, GP(a), 2); return v; }

static int guards_on(void) {
    static int on = -1;
    if (on < 0) {
        on = hos_game_is_totk() && env_on_or("HOS_TOTK_GUARDS", 1);
        if (hos_game_is_totk())
            hos_log("totk: the ability target and the model scene's report handle are %s",
                    on ? "checked where the game loads them" : "loaded as shipped (HOS_TOTK_GUARDS=0)");
    }
    return on;
}

/* A site's reaches: a line at the first (to see the site live in a player's log), and the diagnostic
   HOS_TOTK_GUARDS_POISON=<n>: from the site's n-th reach, the first reach where `can` holds (once) answers 1, and the
   callback plants the value of the crash it guards (the holder all ones; for a live handle, its row 2h given the n of
   Weeping of the Empire's crash, the float 0.05), so a run shows the guard catching it, or with HOS_TOTK_GUARDS=0 the
   game's crash. Every other reach answers 0. */
typedef struct { uint64_t reached; int poisoned; } GuardReach;
static int guard_reach(GuardReach *r, const char *site, int can) {
    static long poison = -1;
    if (poison < 0) {
        const char *v = getenv("HOS_TOTK_GUARDS_POISON");
        poison = v ? strtol(v, NULL, 10) : 0;
        if (poison < 0) poison = 0;
    }
    const uint64_t n = __atomic_add_fetch(&r->reached, 1, __ATOMIC_RELAXED);
    if (n == 1) hos_log("totk: %s: first reached", site);
    if (!poison || !can || n < (uint64_t)poison || __atomic_exchange_n(&r->poisoned, 1, __ATOMIC_RELAXED)) return 0;
    hos_log("totk: %s: reach %llu poisoned (HOS_TOTK_GUARDS_POISON)", site, (unsigned long long)n);
    return 1;
}

/* [a, a + n) mapped and, for a write, not in the image */
static int guard_writable(uint64_t a, uint64_t n) {
    const int cls = hos_mem_region(a, n);
    return cls && cls != GUARD_IMAGE;
}

/* NULL when the game's code can follow the actor without a fault, else what would fault */
static const char *guard_actor_faults(uint64_t actor) {
    if (!hos_mem_region(actor, GUARD_ACTOR_SPAN)) return "actor not mapped";
    /* f_8018d6ac follows a non-null link record unless the actor's state word +0x24 is 7..11: it stores the record,
       updates +0x50 atomically and later compares +0x40 and +0x48 */
    const uint64_t link = guard_u64(actor + 0x1a8);
    if (link && guard_u32(actor + 0x24) - 7 >= 5 && !guard_writable(link + 0x40, 0x18)) return "link record not writable";
    /* f_80aeeabc: the component +0x228 (none: it returns 0 and the game stops), its +0xb0 */
    const uint64_t comp = guard_u64(actor + 0x228);
    if (!comp) return NULL;
    if (!hos_mem_region(comp + 0xb0, 8)) return "component not mapped";
    /* f_8026d5b0: a cas on the reference's +0x90 (none: the game's cbz x0 skips it) */
    const uint64_t ref = guard_u64(comp + 0xb0);
    if (ref && !guard_writable(ref + 0x90, 4)) return "reference word not writable";
    return NULL;
}

static void guard_note(uint64_t *count, const char *what, const char *why, uint64_t a, uint64_t b) {
    const uint64_t n = __atomic_add_fetch(count, 1, __ATOMIC_RELAXED);
    if (n <= 20 || !(n & (n - 1)))
        hos_log("totk: %s, the game would fault on it (%s): %#llx %#llx; %llu so far", what, why, (unsigned long long)a,
                (unsigned long long)b, (unsigned long long)n);
}

/* (the site totk.abilityTarget, f_81c69a2c+0x90 at `ldr x21, [x8]`: x8 the result holder, x21 its first word, the
   target actor) A worker's site. */
int hos_site_totk_ability_target(Ctx *c) {
    static GuardReach reach;
    if (guard_reach(&reach, "ability target", 1)) c->x[8] = ~0ull;
    const uint64_t holder = c->x[8];
    if (!guards_on()) {
        c->x[21] = guard_u64(holder);
        return 0;
    }
    static uint64_t dropped, checked;
    const char *why = NULL;
    uint64_t actor = 0;
    if (holder >> 63) why = "holder negative";   /* (all ones and the like: no heap address has the top bit) */
    else if (!hos_mem_region(holder, 8)) why = "holder not mapped";
    else if ((actor = guard_u64(holder)) && !(actor & 1)) why = guard_actor_faults(actor);
    if (why) {
        guard_note(&dropped, "ability target dropped", why, holder, actor);
        c->x[21] = 0;
        return 0;
    }
    if (actor && !(actor & 1) && __atomic_add_fetch(&checked, 1, __ATOMIC_RELAXED) == 1)
        hos_log("totk: ability: first target checked (HOS_TOTK_GUARDS=0: no check)");
    c->x[21] = actor;
    return 0;
}

/* (the site totk.reportHandle, f_8049a2dc+0x34c at `ldrsh x1, [x16, x15, lsl #1]`: x16 the object's handles (obj+0x98),
   x15 the side, x12 the report rows (16 bytes each), x1 the handle) A worker's site. */
int hos_site_totk_report_handle(Ctx *c) {
    const uint64_t slot = c->x[16] + (c->x[15] << 1);
    static GuardReach reach;
    if (guard_reach(&reach, "report handle",
                    guard_i16(slot) >= 0 && hos_mem_region(c->x[12] + ((uint64_t)guard_i16(slot) << 5), 4))) {
        const uint32_t bad = 0x3d4ccccd;   /* (Weeping of the Empire's crash: row 2h's n the float 0.05) */
        hos_guest_copy(c->x[12] + ((uint64_t)guard_i16(slot) << 5), &bad, 4);
    }
    const int64_t h = guard_i16(slot);
    c->x[1] = (uint64_t)h;
    if (h == -1 || !guards_on()) return 0;
    static uint64_t reset;
    const char *why = NULL;
    const uint64_t row = c->x[12] + ((uint64_t)h << 5);   /* (row 2h: its first word n) */
    uint32_t n = 0;
    if (h < 0) why = "handle negative";
    else if (!hos_mem_region(row, 4)) why = "row not mapped";
    else if ((n = guard_u32(row)) >= 0x8000) why = "row index out of range";
    if (!why) return 0;
    guard_note(&reset, "model scene report handle reset", why, (uint64_t)h, n);
    const uint16_t none = 0xffff;
    hos_guest_copy(slot, &none, 2);   /* (the write, then its mark) */
    c->x[1] = (uint64_t)-1;
    return 0;
}

/* (the site totk.hitListEmpty, f_82a039c0+0x3c4, a jump before `ldr x8, [x21]`: the hit list's count the u32 at sp)
   Non-zero (the jump to the game's count check at +0x3d4) for an empty list. A worker's site. */
int hos_site_totk_hit_list_empty(Ctx *c) {
    static GuardReach reach;
    const uint64_t sp = c->x[31];
    if (guard_reach(&reach, "hit list", 0) || !guards_on() || !hos_mem_region(sp, 4) || guard_u32(sp)) return 0;
    static uint64_t skipped;
    guard_note(&skipped, "empty charged-attack hit list skipped", "its first item is stale stack data", sp,
               hos_mem_region(sp + 8, 8) ? guard_u64(sp + 8) : 0);
    return 1;
}

/* (the site totk.brokenVariant, f_809a6bbc+0x94, a jump before `ldr w8, [x0]`: x0 the model group's first enabled variant)
   Non-zero (the jump to +0xd4, as the function's own null tests) for none. A worker's site. */
int hos_site_totk_broken_variant(Ctx *c) {
    static GuardReach reach;
    if (guard_reach(&reach, "broken variant", 0) || !guards_on() || c->x[0]) return 0;
    static uint64_t skipped;
    guard_note(&skipped, "destructible actor with no model variant on, its type not read", "every piece is broken", c->x[19],
               c->x[20]);
    return 1;
}
