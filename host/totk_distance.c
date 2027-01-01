/* (totk) Draw distance: how far TotK's scenery is drawn (fix/view).

   The game's actor table, RSDB/ActorInfo.Product.*.rstbl.byml.zs, holds two radii for each kind of actor: DisplayRadius,
   within which it is drawn, and LoadRadius, within which it exists (100 m more). When the game opens the table it is
   served rewritten (host/nn_fs.c OpenFile, through hos_ultrawide_redirect) from the game folder's cache/totk-distance/,
   made there at each start from the player's own game, or from the table a mod has in its place: the scenery's
   DisplayRadius (terrain pieces, rocks, trees, ruins, caves; not creatures, people, items or effects) times the setting,
   1000 m at most, and its LoadRadius at least 20 m past it, 1050 m at most and never less than the game's. A radius past
   1000 m stays. Every value is written in place, so the file's size, and with it the resource size table, holds.

   The method, the kinds and the limits are TotK Recomp's runtime/draw_distance.c (00f2d1d4; MIT, Copyright (c) 2026
   Valiantsin Dzerakh), the kinds there after TromptZ's TotK Draw Distance Patcher. Its other half, the LOD profiles'
   AreaMiddle0DistanceScale, is left out: every field beside it says how often a distant actor is computed, not drawn.

   **The memory**: actors live in ActorInstanceHeap, in Actor. Over the game's own placement files, on a 200 m grid of the
   map at four heights, the actors a setting adds take at most 14 MiB (120 %), 35 MiB (135 %) or 44 MiB (150 %), and 8 MiB
   at 150 % in the median (docs/totk/branch-view.md). host/totk_heap.c grows both heaps by more than that when it
   rewrites the HeapDef, which the game reads first; with the heaps not grown the radii stay the game's.

   **Nearer** (70 and 50 %, fix/deck41): for a PC whose processor is the limit. The DisplayRadius alone is made shorter: the
   LoadRadius stays, so the same actors exist, with their collision, and the heaps need nothing. A radius of 1000 m and more
   (the landmarks) stays. Standing at Lookout Landing 50 % is 5 % less work a frame for the processor, with Shadow distance at
   50 % too 6 % and 12 % fewer draws (docs/totk/branch-deck41.md).

   Setting (Graphics > Detail, TotK only, read at the start): Draw distance (HOS_TOTK_DRAW_DISTANCE: 0 the game's, or 120,
   135, 150, 70, 50). */
#include "hos.h"
#include "hos_paths.h"
#include "game_settings.h"
#include "../game/game.h"
#include "totk_distance.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

uint8_t *hos_totk_read_served(const char *rel, size_t *n, size_t limit, int *mod);   /* (host/totk_heap.c) */
int hos_zs_write(const char *path, const uint8_t *data, size_t n);

#define DISPLAY_MOST 1000.0f
#define LOAD_MOST 1050.0f
#define LOAD_PAST 20.0f

/* The row's choices: percent of the game's radii (100 the game's), and MiB more for the actor heaps. The nearer ones are
   after the further ones: a settings file holds the choice's number */
static const struct { int pct, mib; } choices[] = {{100, 0}, {120, 32}, {135, 64}, {150, 64}, {70, 0}, {50, 0}};

/* A choice made valid: another number is the game's */
static int valid(int choice) { return choice > 0 && choice < (int)(sizeof choices / sizeof choices[0]) ? choice : 0; }
int hos_totk_distance_pct(int choice) { return choices[valid(choice)].pct; }
uint32_t hos_totk_distance_heap_kib(int choice) { return (uint32_t)choices[valid(choice)].mib * 1024; }

/* ---- the table: a BYML of version 7 whose root is an array of records */
static int u32_at(const uint8_t *p, size_t n, size_t off, uint32_t *v) {
    if (off > n || n - off < 4) return 0;
    memcpy(v, p + off, 4);
    return 1;
}
static size_t u24_at(const uint8_t *p, size_t off) { return (size_t)p[off] | (size_t)p[off + 1] << 8 | (size_t)p[off + 2] << 16; }
/* String `index` of the string table at `table`; NULL when it does not lie whole in the file */
static const char *string_at(const uint8_t *p, size_t n, uint32_t table, size_t index) {
    uint32_t off;
    if (table < 16 || table > n - 4 || p[table] != 0xc2 || index >= u24_at(p, table + 1) ||
        !u32_at(p, n, table + 4 + index * 4, &off) || off >= n - table)
        return NULL;
    const char *s = (const char *)p + table + off;
    return memchr(s, 0, n - table - off) ? s : NULL;
}
static int scenery(const char *category) {
    static const char *const kinds[] = {"MapStatic", "MapMerged", "MapActive", "MapActiveNearOnly", "ObjectGeneral",
                                        "ObjectGeneralActive", "ObjectStatic", "ObjectImmortal", "Cave"};
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
        if (!strcmp(category, kinds[i])) return 1;
    return 0;
}

/* The table p[0..n) with the scenery's radii at `pct` percent, in place: how many kinds of actor changed; -1, with nothing
   changed, when it is no such table (read through once before anything is written) */
int hos_totk_distance_apply(uint8_t *p, size_t n, int pct) {
    uint32_t keys, strings, root;
    if (n < 20 || memcmp(p, "YB\x07\0", 4) || !u32_at(p, n, 4, &keys) || !u32_at(p, n, 8, &strings) ||
        !u32_at(p, n, 12, &root) || root < 16 || root > n - 4 || p[root] != 0xc0)
        return -1;
    const size_t count = u24_at(p, root + 1), types = root + 4, records = types + ((count + 3) & ~(size_t)3);
    if (records > n || count > (n - records) / 4) return -1;
    int changed = 0;
    for (int write = 0; write < 2; write++)
        for (size_t i = 0; i < count; i++) {
            uint32_t at;
            if (p[types + i] != 0xc1) continue;
            if (!u32_at(p, n, records + i * 4, &at) || at < 16 || at > n - 4 || p[at] != 0xc1) return -1;
            const size_t fields = u24_at(p, at + 1);
            if (fields > (n - at - 4) / 8) return -1;
            const char *category = NULL;
            size_t display_at = 0, load_at = 0;
            for (size_t j = 0; j < fields; j++) {
                const size_t e = (size_t)at + 4 + j * 8;
                const char *key = string_at(p, n, keys, u24_at(p, e));
                if (!key) return -1;
                if (!strcmp(key, "Category") && p[e + 3] == 0xa0) {
                    uint32_t v;
                    memcpy(&v, p + e + 4, 4);
                    if (!(category = string_at(p, n, strings, v))) return -1;
                } else if (!strcmp(key, "DisplayRadius") && p[e + 3] == 0xd2) {
                    display_at = e + 4;
                } else if (!strcmp(key, "LoadRadius") && p[e + 3] == 0xd2) {
                    load_at = e + 4;
                }
            }
            if (!write || !category || !display_at || !load_at || !scenery(category)) continue;
            float display, load;
            memcpy(&display, p + display_at, 4);
            memcpy(&load, p + load_at, 4);
            if (!(display > 0.0f && display < DISPLAY_MOST && load > 0.0f && isfinite(load))) continue;
            const float further = fminf(display * (float)pct / 100.0f, DISPLAY_MOST);
            if (pct >= 100 ? further <= display : further >= display) continue;
            const float loaded = pct > 100 ? fmaxf(load, fminf(further + LOAD_PAST, LOAD_MOST)) : load;
            memcpy(p + display_at, &further, 4);
            memcpy(p + load_at, &loaded, 4);
            changed++;
        }
    return changed;
}

/* ---- the file */
int hos_totk_distance_choice(void) {
    return hos_game_is_totk() ? valid(HOS_SETTING_START(totk_draw_distance, 0)) : 0;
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

/* (host/totk_layout.c hos_ultrawide_redirect, for host/nn_fs.c OpenFile) The file to read in place of the RomFS file
   `rel`: TotK's actor table with the scenery's radii further. 1 with *out; 0 the game's own */
int hos_totk_distance_redirect(const char *rel, char *out, size_t cap) {
    static const char head[] = "RSDB/ActorInfo.Product.", tail[] = ".rstbl.byml.zs";
    const size_t len = strlen(rel);
    if (_strnicmp(rel, head, sizeof head - 1) || len < sizeof head + sizeof tail - 2 ||
        _stricmp(rel + len - (sizeof tail - 1), tail))
        return 0;
    const int choice = hos_totk_distance_choice();
    if (!choice) return 0;
    static volatile LONG state;   /* 0 not made, 1 being made, 2 made, 3 none */
    static char of[MAX_PATH], path[MAX_PATH];
    if (InterlockedCompareExchange(&state, 1, 0) == 0) {
        LONG result = 3;
        size_t n = 0;
        uint8_t *d = NULL;
        int mod = 0;   /* (issue 22: a mod's actor table keeps the actors it adds; the game's own took its place here) */
        const int pct = hos_totk_distance_pct(choice);
        snprintf(of, sizeof of, "%s", rel);
        if (pct > 100 && !hos_totk_heap_actors_grown()) {
            hos_log("totk: draw distance: the actor heap was not grown (host/totk_heap.c): the game's own distances");
        } else if (!(d = hos_totk_read_served(rel, &n, 64u << 20, &mod))) {
            hos_log("totk: draw distance: %s could not be read: the game's own distances", rel);
        } else {
            const int changed = hos_totk_distance_apply(d, n, pct);
            char dir[MAX_PATH], sub[MAX_PATH];
            if (changed > 0 && game_dir(dir, sizeof dir)) {
                snprintf(sub, sizeof sub, "%scache", dir), CreateDirectoryA(sub, NULL);
                snprintf(sub, sizeof sub, "%scache/totk-distance", dir), CreateDirectoryA(sub, NULL);
                if (snprintf(path, sizeof path, "%s/%s", sub, strrchr(rel, '/') + 1) < (int)sizeof path && hos_zs_write(path, d, n))
                    result = 2;
            }
            if (result == 2) hos_log("totk: draw distance: %d kinds of scenery drawn %d %% as far (Draw distance)%s", changed, pct,
                                     mod ? ", in a mod's actor table" : "");
            else hos_log("totk: draw distance: %s: %s: the game's own distances", rel,
                         changed > 0 ? "the file could not be written" : "not a table this build knows");
        }
        free(d);
        InterlockedExchange(&state, result);
    }
    while (state == 1) Sleep(1);
    if (state != 2 || _stricmp(of, rel)) return 0;
    snprintf(out, cap, "%s", path);
    return 1;
}
