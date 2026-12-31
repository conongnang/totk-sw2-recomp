/* (totk) TotK's object pick under the screen's centre: a target the game would fault on dropped (fix/camcrash, issue #4).

   Each frame the game draws the objects under the centre of the view into a small integer render target, each pixel
   the address of the object's pick record (64 bits in four 16-bit channels), and reads one pixel back on the CPU
   frames later (f_8044d094: the texel at (0, 0) packed as R << 48 | G << 32 | B << 16 | A into the view's entry
   +0x1750). The graphics manager hands that address to whoever registered for the pick (f_806d67a8, the entry copied
   to [manager+0xcc0]+0x8): the Purah Pad's camera (f_821ffa9c, its object +0x218) and two more readers (f_820af5dc,
   f_820bd4f8). Each loads the record's first word, a tagged pointer: bit 0 clear is an actor, which the camera links
   (f_8018d6ac: the actor's +0x10, +0x24, +0x1a8, the link record's +0x40..+0x57 written) and asks for its component
   (+0x228, then +0x1c8 and its +0x20); bit 0 set is another kind of object that only serves as a key. Here the texel
   read back is (0, 0x10, 0, 0) or zero every time (runs cam-rb1, cam-rb2: the read-back textures' memory holds
   00 00 10 00 00 00 00 00), so the record is always 0x1000000000, the start of the heap, whose first word is 0x3c00 (a
   half float 1.0): the camera crashed reading guest 0x3c10 the first time it opened, every time (issue #4, on
   ModuleSystemWorker3; run camcrash-main on main's build). Why the pick pass's texel lacks its low 32 bits is not
   found yet (docs/totk/branch-camcrash.md); a record freed between the draw and the read would fault the same way.

   TotK Recomp met the same class at the abilities' pick (Ultrahand, Recall: runtime/ov_ability.c, patch set
   ability_guard, "the random crash reading 0xffffffffffffffff during an ability pick"; MIT, Copyright (c) 2026
   Valiantsin Dzerakh, after UltraTears' ability target guard) and checks the target where the game loads it. The same
   here at the three loads of the pick's record (sites totk.pickTargetCamera, totk.pickTargetB, totk.pickTargetC,
   `replace` of the `ldr`): a target is dropped (the load gives 0, which each reader skips as an empty pick, for that
   frame) only where the game's own code would fault on it: the record not mapped, the actor not mapped over the fields
   the camera reads, the link record the game writes not mapped or in the image, the component or its object not
   mapped. Any other word goes on exactly as the game reads it; a null or tagged word goes back unchanged.

   HOS_TOTK_PICK_GUARD=0: the game's loads as shipped. HOS_TOTK_PICK_LOG=1: a line for each target the camera reads that
   differs from the one before it (the record, its word), and of each read-back texel that differs (site
   totk.pickReadback), to see a bad one coming in a player's log. */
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

/* HOS_TOTK_PICK_LOG=1: every 31st read of the camera's pick (the read-back targets are two sets in turn: an odd step shows
   both), what decides whether the subject is named: the pick's screen box (the block x23 +0x10: left, top, right, bottom
   in parts of the picture), and the viewfinder's (`[camera+0x210]`): its frame (+0x98), the smallest part of the frame's
   area the subject's box must fill to be named (+0x168, below 0 for the default of 170 points each way), how long it has
   not (+0x178, named under 15 frames), whether it is (+0x165) and its name (+0x110). */
static void pick_log_box(uint64_t camera, uint64_t block) {
    static uint64_t calls;
    if (calls++ % 31) return;
    if (!hos_mem_region(block, 0x20) || !hos_mem_region(camera + 0x210, 8)) return;
    const uint64_t view = pick_u64(camera + 0x210);
    if (!view || !hos_mem_region(view, 0x180)) return;
    float box[4], frame[4], least, away;
    char name[65] = "";
    memcpy(box, GP(block + 0x10), sizeof box);
    memcpy(frame, GP(view + 0x98), sizeof frame);
    memcpy(&least, GP(view + 0x168), 4);
    memcpy(&away, GP(view + 0x178), 4);
    const uint64_t text = pick_u64(view + 0x110);
    if (text && hos_mem_region(text, 64)) memcpy(name, GP(text), 64);
    hos_log("totk: pick: box %.4f %.4f %.4f %.4f; the viewfinder's frame %.1f %.1f %.1f %.1f, least part %.4f, away for "
            "%.1f frames, named %u, '%s'", box[0], box[1], box[2], box[3], frame[0], frame[1], frame[2], frame[3], least, away,
            pick_u32(view + 0x164) >> 8 & 0xff, name);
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
    if (log) pick_log_box(c->x[19], c->x[23]);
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

/* (the site totk.pickReadback, f_8044d094 before `ldp w8, w9, [sp, #0x48]`: the read-back texel's four channels at
   sp+0x48 as f_8068f650 read them, its texture accessor at sp+0x58, the texture at x21) A diagnostic: with
   HOS_TOTK_PICK_LOG=1, a line for each texel that differs from the one before (at most 200): the channels, the
   accessor's data address, format index and pitch, so a wrong pick value can be traced to its texture. */
int hos_site_totk_pick_readback(Ctx *c) {
    static int log = -1;
    static uint32_t last[4];
    static int lines;
    if (log < 0) log = hos_game_is_totk() && env_on_or("HOS_TOTK_PICK_LOG", 0);
    if (!log || lines >= 200) return 0;
    const uint64_t sp = c->x[31];
    if (!hos_mem_region(sp + 0x48, 0x10 + 0x118)) return 0;
    uint32_t ch[4];
    memcpy(ch, GP(sp + 0x48), sizeof ch);
    if (!memcmp(ch, last, sizeof ch) && lines) return 0;
    memcpy(last, ch, sizeof ch);
    lines++;
    const uint64_t acc = sp + 0x58;
    const uint64_t base = pick_u64(acc + 0x28), mem = pick_u64(acc + 0x40);
    uint64_t off = 0;
    if (mem && hos_mem_region(mem + 0x10, 8)) {
        const uint64_t pool = pick_u64(mem + 0x10);
        if (pool && hos_mem_region(pool + 0x100, 8)) off = pick_u64(pool + 0x100);
    }
    uint64_t bytes = 0;
    if (off && hos_mem_region(off + base, 8)) bytes = pick_u64(off + base);
    hos_log("totk: pick readback: channels %#x %#x %#x %#x; texture %#llx, accessor data %#llx + %#llx (8 bytes %016llx), "
            "format index %u, pitch %u", ch[0], ch[1], ch[2], ch[3], (unsigned long long)c->x[21],
            (unsigned long long)base, (unsigned long long)off, (unsigned long long)bytes, pick_u32(acc + 0x110),
            pick_u32(acc + 0x114));
    return 0;
}
