/* (totk) Why TotK starts its panic Blood Moon, in the log (fix/bloodmoon31, GitHub issue 31).

   TotK's world manager looks at eleven limits every frame (the Switch 2 Edition's image 0x820861d4 to 0x82086558: the
   resource memory, actors, physics) and starts a Blood Moon, which unloads the world, when one is reached. It prints
   "MSF" and a letter for each limit reached, one nn::diag call each (0x82086650). The letters say nothing to a reader,
   and not how near the other limits were or which settings were on: one line here says it all, when the game has printed
   its last (empty) piece. HOS_TOTK_SHORTAGE_TRACE=<seconds>: the figures as a line every that many seconds too, with the
   least room and the fewest resources the game could still let go of since the last line.

   The resource memory's own rule (0x80962410, the resource manager's eviction): it keeps resources no actor uses in a
   list, oldest first, and lets go of them while the room it may still map (total - used, QueryMemoryInfo) is under its
   target (+0x20). The list empty and the room still under its limit (+0x28): reason R. So a small room alone is how
   the game runs; an empty list with it is the shortage. */
#include "hos.h"
#include "../game/game.h"
#include "game_settings.h"
#include <stdio.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* The GOT entries of the game's managers (build 6fc84352: only behind hos_game_is_totk) */
#define RES_GOT 0x83acfb70ull     /* [[RES_GOT]] + 0x20, + 0x38: the resource manager's memory */
#define WORLD_GOT 0x83ac2c78ull   /* [[WORLD_GOT]] + 0xc8: the physics system */
#define HANDLES_GOT 0x83ac2c20ull /* [[HANDLES_GOT]] + 0x444: flags and, from bit 3 on, handles left */
#define COUNT_GOT 0x83ac2d88ull   /* [[COUNT_GOT]] + 0x3c: reason P's count, 547 at most */

typedef struct {
    uint64_t mapped, room, target, limit;   /* bytes */
    int idle;                               /* resources in the list nobody uses; -1: no manager yet */
    int p, handles;                         /* reasons P and Bd's figures */
    int bodies, bodies_max, rr, rr_max;     /* reasons Cs and Rr's, 97 % of each the limit */
} Shortage;

static uint64_t at(uint64_t base, uint64_t off) {
    uint64_t v = 0;
    const void *p = base ? hos_guest_range(base + off, 8) : NULL;
    if (p) memcpy(&v, p, 8);
    return v;
}
static int at32(uint64_t base, uint64_t off) { return (int)(uint32_t)at(base, off); }

uint64_t hos_mapped_pages(void);   /* (host/hos_mem.c) */
uint64_t hos_room_left(void);
static Shortage look(void) {
    Shortage s = {.idle = -1};
    s.mapped = hos_mapped_pages(), s.room = hos_room_left();
    const uint64_t res = at(at(at(at(RES_GOT, 0), 0), 0x20), 0x38);
    if (res) s.target = at(res, 0x20), s.limit = at(res, 0x28), s.idle = at32(res, 0x60);
    s.p = at32(at(at(COUNT_GOT, 0), 0), 0x3c);
    s.handles = (at32(at(at(HANDLES_GOT, 0), 0), 0x444) & 0x3ffff) >> 3;
    const uint64_t ph = at(at(at(WORLD_GOT, 0), 0), 0xc8), b = at(at(ph, 0x10), 0x10), r = at(ph, 0xd0);
    if (b) s.bodies_max = at32(b, 0x10), s.bodies = at32(b, 0x20) + at32(b, 0xe8) - at32(b, 0xec);
    if (r) s.rr_max = at32(r, 0x588), s.rr = at32(r, 0x5a0) + at32(r, 0x5a4);
    return s;
}
static int figures(char *out, size_t cap, const Shortage *s) {
    return snprintf(out, cap, "resource memory %llu MB mapped, %.1f MB free (target %.1f, limit %.1f), %d idle resources; "
                              "P %d of 547; Bd %d left; Cs %d of %d; Rr %d of %d",
                    (unsigned long long)(s->mapped >> 20), s->room / 1048576.0, s->target / 1048576.0, s->limit / 1048576.0,
                    s->idle, s->p, s->handles, s->bodies, s->bodies_max, s->rr, s->rr_max);
}

/* When the game last said it ran short (hos_now_ns; 0: not since its last Blood Moon) */
static int64_t said_at;

/* One piece of the game's own log (host/nn_diag.c). The pieces come from one thread, one after the other */
void hos_totk_shortage_piece(const char *text) {
    static _Thread_local char letters[64];
    static _Thread_local int on;
    if (!strcmp(text, "MSF")) {
        on = 1, letters[0] = 0;
        return;
    }
    if (!on) return;
    if (text[0] && strlen(letters) + strlen(text) + 2 < sizeof letters) {
        if (letters[0]) strcat(letters, " ");
        strcat(letters, text);
        return;
    }
    on = 0;
    if (!hos_game_is_totk()) return;
    (void)__atomic_exchange_n(&said_at, hos_now_ns(), __ATOMIC_ACQ_REL);
    char line[400];
    const Shortage s = look();
    figures(line, sizeof line, &s);
    int hos_totk_distance_choice(void), hos_totk_distance_pct(int choice);
    hos_log("totk: the game starts a Blood Moon because it ran short (reason %s): %s", letters[0] ? letters : "none said", line);
    hos_log("totk: settings then: Draw distance %d %%, Grass distance %d %%, Shadow distance %d %%, Shadow resolution choice %d",
            hos_totk_distance_pct(hos_totk_distance_choice()), HOS_SETTING_START(totk_grass_range, 100),
            HOS_SETTING_START(totk_shadow_range, 100), HOS_SETTING_START(totk_shadow_resolution, 0));
}

/* A movie opened (host/nn_fs.c): the Blood Moon's own (Movie/DmT_SY_BloodyMoon*) says one begins, and whether the game had
   just run short; else it is the game's schedule (midnight, once enough play time has passed) or its story. A save made
   just before a scheduled one gives it again at each load */
void hos_totk_movie_opened(const char *path) {
    if (!strstr(path, "BloodyMoon") || !hos_game_is_totk()) return;
    const int64_t said = __atomic_exchange_n(&said_at, 0, __ATOMIC_ACQ_REL);
    if (said) hos_log("totk: a Blood Moon begins, %.0f s after the game ran short (the line above says of what)", (hos_now_ns() - said) / 1e9);
    else hos_log("totk: a Blood Moon begins, and the game had not run short: its own schedule or story");
}

/* At each present (host/totk_frame.c), `now` in ns */
void hos_totk_shortage_presented(int64_t now) {
    static int every = -1;
    if (every < 0) every = hos_game_is_totk() ? env_int("HOS_TOTK_SHORTAGE_TRACE", 0) : 0;
    if (every <= 0) return;
    static int64_t next;
    static uint64_t least = ~0ull;
    static int fewest = 1 << 30;
    const Shortage s = look();
    if (s.room < least) least = s.room;
    if (s.idle >= 0 && s.idle < fewest) fewest = s.idle;
    if (now < next) return;
    char line[400];
    figures(line, sizeof line, &s);
    hos_log("totk: shortage trace: %s; least since: %.1f MB free, %d idle", line, least / 1048576.0, fewest == 1 << 30 ? -1 : fewest);
    next = now + every * 1000000000ll, least = ~0ull, fewest = 1 << 30;
}
