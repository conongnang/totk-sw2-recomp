/* (totk) TotK's dynamic texture heap grown with the picture (host/totk_display.c decides the picture).

   agl's DynamicTextureAllocator is one fixed heap, "DynamicTextureAllocatorMem" in
   System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs, carved from "Graphics". The Switch 2 Edition sizes it for its
   own 2560x1440 picture: with a larger one (3200x1800, 3840x2160) opening the inventory crashed every time, in the game's
   lookup of a render target by size (f_804d40a0: no entry of the asked size, and the path that makes one skipped, then
   its +0xa0 read from null; runs crash-r1, crash-100, crash-1800, crash-late), where 1920x1080 and 2560x1440 ran on
   (crash-1080, crash-1440) and 4K with the display sites off too (crash-nodisp). TotK Recomp found the same heap running
   out above the Switch 1's 1920x1080 and grows both heaps by the shipped size times the picture's pixels over the game's
   own, plus the scene's over its own (runtime/resolution.c res_heap_extra_kib and res_heapdef_build; MIT, Copyright (c)
   2026 Valiantsin Dzerakh, after MacNativeGames games/totk/runtime, MIT, Copyright (c) 2026 MacNativeGames contributors).
   The same here over 2560x1440 and its 1920x1080 scene. The table is served rewritten (host/nn_fs.c OpenFile, through
   hos_ultrawide_redirect) from the game folder's cache/totk-heap/<w>x<h>/, its sizes changed in place. The game's heap
   (8638 MB of the console's 9809) has the room: nothing else is made smaller.

   (issue 22) The game reads its 26 RSDB tables at the start into one more fixed heap of the HeapDef, "RSDB", which its own
   rows nearly fill: a mod that adds actors ran it out, and the game does not look at the null it gets. That heap is grown
   too, always (hos_totk_heapdef_grow_rsdb). A mod's own HeapDef is grown in the game's place.

   HOS_TOTK_HEAP=0: the game's own sizes, all of them. HOS_TOTK_RSDB_HEAP=<KiB>: what the RSDB heap gets more (4096; 0 the
   game's own size). */
#include "hos.h"
#include "hos_paths.h"
#include "../game/game.h"
#include "totk_quality.h"
#include "totk_distance.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

void hos_totk_picture_size(uint32_t *w, uint32_t *h);
void hos_totk_scene_now(uint32_t *w, uint32_t *h);
uint8_t *hos_zs_read_romfs(const char *rel, size_t *n, size_t limit);
uint8_t *hos_zs_read(const char *path, size_t *n, size_t limit);
int hos_zs_write(const char *path, const uint8_t *data, size_t n);

enum { GAME_PW = 2560, GAME_PH = 1440, GAME_SW = 1920, GAME_SH = 1080 };

/* ---- the BYML table: TotK Recomp's reader (runtime/resolution.c), as it is ---- */
typedef struct { uint8_t *p; size_t n; uint32_t keys; } Byml;
static int u32_at(const Byml *b, size_t off, uint32_t *v) {
    if (off + 4 > b->n) return 0;
    memcpy(v, b->p + off, 4);
    return 1;
}
static const char *key_name(const Byml *b, uint32_t k) {
    uint32_t head, at;
    if (!u32_at(b, b->keys, &head) || (head & 0xff) != 0xc2 || k >= head >> 8 || !u32_at(b, b->keys + 4 + 4 * k, &at) ||
        b->keys + at >= b->n || !memchr(b->p + b->keys + at, 0, b->n - b->keys - at))
        return NULL;
    return (const char *)b->p + b->keys + at;
}
static size_t field(const Byml *b, uint32_t node, const char *name, uint8_t type) {
    uint32_t head;
    if (!u32_at(b, node, &head) || (head & 0xff) != 0xc1) return 0;
    for (uint32_t i = 0; i < head >> 8; i++) {
        uint32_t e;
        if (!u32_at(b, node + 4 + 8 * (size_t)i, &e)) return 0;
        const char *k = key_name(b, e & 0xffffff);
        if (k && !strcmp(k, name)) return e >> 24 == type ? node + 8 + 8 * (size_t)i : 0;
    }
    return 0;
}
static size_t heap_size_field(const Byml *b, uint32_t heaps, const char *heap) {
    size_t at = field(b, heaps, heap, 0xc1);
    uint32_t node;
    return at && u32_at(b, at, &node) ? field(b, node, "Size", 0xd1) : 0;
}

/* The growth in KiB of a heap of `kib` for a picture pw x ph and a scene sw x sh, in whole MiB: its size times the pixels
   over the game's own picture and scene (TotK Recomp's formula, the Switch 2's sizes); 0 at or under them */
uint32_t hos_totk_heap_growth_kib(uint32_t kib, uint32_t pw, uint32_t ph, uint32_t sw, uint32_t sh) {
    const double grow = fmax(0.0, (double)pw * ph / ((double)GAME_PW * GAME_PH) - 1.0) +
                        fmax(0.0, (double)sw * sh / ((double)GAME_SW * GAME_SH) - 1.0);
    if (grow <= 0) return 0;
    return (uint32_t)ceil(kib * (1.0 + grow) / 1024.0) * 1024 - kib;
}

/* A HeapDef (the raw table d[0..n)) with DynamicTextureAllocatorMem and Graphics grown for the picture and scene and by
   `more` KiB (fix/shadowq: a fixed sun shadow map above the game's, hos_totk_shadow_heap_kib), and the grass heap "草"
   for a grass range of `grass_pct` percent (hos_totk_grass_heap_kib; its sizes before and after in grass[0..1], 0 when
   not grown), in place: 1 when changed (DynamicTextureAllocatorMem's and Graphics' sizes before and after in *was / *now),
   0 when it is not such a table or needs no growth */
uint32_t hos_totk_grass_heap_kib(uint32_t kib, int pct);
int hos_totk_heapdef_grow(uint8_t *d, size_t n, uint32_t pw, uint32_t ph, uint32_t sw, uint32_t sh, uint32_t more,
                          int grass_pct, int32_t was[2], int32_t now[2], int32_t grass[2]) {
    Byml b = {d, n, 0};
    uint32_t root, heaps;
    uint16_t ver = 0;
    if (n < 16 || memcmp(d, "YB", 2)) return 0;
    memcpy(&ver, d + 2, 2);
    size_t heaps_at = 0;
    if (ver < 2 || ver > 7 || !u32_at(&b, 4, &b.keys) || !u32_at(&b, 12, &root) ||
        !(heaps_at = field(&b, root, "Heaps", 0xc1)) || !u32_at(&b, heaps_at, &heaps))
        return 0;
    const size_t dta_at = heap_size_field(&b, heaps, "DynamicTextureAllocatorMem"), gfx_at = heap_size_field(&b, heaps, "Graphics");
    if (!dta_at || !gfx_at) return 0;
    memcpy(&was[0], d + dta_at, 4);
    memcpy(&was[1], d + gfx_at, 4);
    if (was[0] <= 0 || was[1] <= 0) return 0;
    grass[0] = grass[1] = 0;
    const size_t grass_at = grass_pct > 100 ? heap_size_field(&b, heaps, "\xe8\x8d\x89") : 0;   /* (草, the grass heap) */
    if (grass_at) {
        memcpy(&grass[0], d + grass_at, 4);
        const uint32_t g = grass[0] > 0 ? hos_totk_grass_heap_kib((uint32_t)grass[0], grass_pct) : 0;
        grass[1] = g ? grass[0] + (int32_t)g : 0;
    }
    const uint32_t extra = hos_totk_heap_growth_kib((uint32_t)was[0], pw, ph, sw, sh) + more;
    now[0] = was[0] + (int32_t)extra, now[1] = was[1] + (int32_t)extra;
    if (!extra && !grass[1]) return 0;
    memcpy(d + dta_at, &now[0], 4);
    memcpy(d + gfx_at, &now[1], 4);
    if (grass[1]) memcpy(d + grass_at, &grass[1], 4);
    return 1;
}

/* A HeapDef's ActorInstanceHeap and Actor, which holds it, grown by `more` KiB in place (fix/view: a longer draw distance
   loads more actors): 1 with the first's size before and after in *was / *now, 0 with nothing changed when they are not there */
int hos_totk_heapdef_grow_actors(uint8_t *d, size_t n, uint32_t more, int32_t *was, int32_t *now) {
    Byml b = {d, n, 0};
    uint32_t root, heaps;
    size_t at[2];
    int32_t size[2];
    if (!more || n < 16 || memcmp(d, "YB", 2) || !u32_at(&b, 4, &b.keys) || !u32_at(&b, 12, &root) ||
        !(at[0] = field(&b, root, "Heaps", 0xc1)) || !u32_at(&b, at[0], &heaps))
        return 0;
    at[0] = heap_size_field(&b, heaps, "ActorInstanceHeap"), at[1] = heap_size_field(&b, heaps, "Actor");
    if (!at[0] || !at[1]) return 0;
    for (int i = 0; i < 2; i++) {
        memcpy(&size[i], d + at[i], 4);
        if (size[i] <= 0) return 0;
    }
    *was = size[0], *now = size[0] + (int32_t)more;
    for (int i = 0; i < 2; i++) size[i] += (int32_t)more, memcpy(d + at[i], &size[i], 4);
    return 1;
}

/* A HeapDef's "RSDB" heap grown by `more` KiB in place (issue 22): 1 with its size before and after in *was / *now, 0 with
   nothing changed when it is not there.

   The game parses each RSDB table of its start into this one heap: an array of records and an array of pointers, 240 + 8
   bytes a row of ActorInfo and 160 + 8 of GameActorInfo (f_808c59a0, f_80893f80), 15,376 rows each. Its own rows take
   about 9.8 MB of the 9728 KiB, and an array that does not fit is null, which the reader of the rows writes to without a
   look (f_8099cf90: with 115 rows added to ActorInfo it was AttachmentActorInfo's array, a later table's). The size
   table (ResourceSizeTable) is another matter: it covers the file, not what is parsed out of it. */
enum { RSDB_MORE_KIB = 4096, RSDB_MORE_MOST = 262144 };   /* (room for about 10,000 more actors, in both tables) */
int hos_totk_heapdef_grow_rsdb(uint8_t *d, size_t n, uint32_t more, int32_t *was, int32_t *now) {
    Byml b = {d, n, 0};
    uint32_t root, heaps;
    size_t at;
    if (!more || n < 16 || memcmp(d, "YB", 2) || !u32_at(&b, 4, &b.keys) || !u32_at(&b, 12, &root) ||
        !(at = field(&b, root, "Heaps", 0xc1)) || !u32_at(&b, at, &heaps) || !(at = heap_size_field(&b, heaps, "RSDB")))
        return 0;
    memcpy(was, d + at, 4);
    if (*was <= 0) return 0;
    *now = *was + (int32_t)more;
    memcpy(d + at, now, 4);
    return 1;
}

/* What the RSDB heap gets more, in KiB (HOS_TOTK_RSDB_HEAP) */
static uint32_t rsdb_more_kib(void) {
    const char *e = getenv("HOS_TOTK_RSDB_HEAP");
    if (!e || !*e) return RSDB_MORE_KIB;
    const long kib = strtol(e, NULL, 10);
    return kib <= 0 ? 0 : kib > RSDB_MORE_MOST ? RSDB_MORE_MOST : (uint32_t)kib;
}

/* The RomFS file `rel` as the game would be served it, decoded: a mod's copy where one has it (*mod 1), else the game's own.
   NULL when that copy cannot be read. What the port rewrites must start from it, or the mod's changes are lost (issue 22) */
uint8_t *hos_totk_read_served(const char *rel, size_t *n, size_t limit, int *mod) {
    char path[1024];   /* (host/nn_fs.c HOS_FS_PATH) */
    *mod = hos_mods_file(rel, path, sizeof path);
    return *mod ? hos_zs_read(path, n, limit) : hos_zs_read_romfs(rel, n, limit);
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

/* The game was given a HeapDef with the actor heaps grown (host/totk_distance.c asks, before it lengthens the radii) */
static volatile LONG actors_grown;
int hos_totk_heap_actors_grown(void) { return actors_grown != 0; }

/* (host/totk_layout.c hos_ultrawide_redirect, for host/nn_fs.c OpenFile) The file to read in place of the RomFS file
   `rel`: TotK's HeapDef with its dynamic texture heap grown for the picture. 1 with *out; 0 the game's own */
int hos_totk_heapdef_redirect(const char *rel, char *out, size_t cap) {
    if (!hos_game_is_totk() || _stricmp(rel, "System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs")) return 0;
    /* (with HOS_TOTK_DISPLAY=0 too: the picture's sizes are then the game's own, which grow nothing, and the shadow map and
       the grass range still need their memory) */
    static volatile LONG state;   /* 0 not made, 1 being made, 2 made, 3 none */
    static char path[MAX_PATH];
    if (InterlockedCompareExchange(&state, 1, 0) == 0) {
        LONG result = 3;
        uint32_t pw, ph, sw, sh;
        hos_totk_picture_size(&pw, &ph);
        hos_totk_scene_now(&sw, &sh);
        size_t n = 0;
        int mod = 0;
        uint8_t *d = env_on_or("HOS_TOTK_HEAP", 1) ? hos_totk_read_served(rel, &n, 64u << 20, &mod) : NULL;
        int32_t was[2] = {0}, now[2] = {0}, grass[2] = {0}, actors[2] = {0}, rsdb[2] = {0};
        const TotkQuality *q = hos_totk_quality();   /* (fix/shadowq: a larger sun shadow map, a longer grass range) */
        const uint32_t more = hos_totk_shadow_heap_kib(q->shadow);
        const int actors_more = d && hos_totk_heapdef_grow_actors(d, n, hos_totk_distance_heap_kib(hos_totk_distance_choice()),
                                                                  &actors[0], &actors[1]);
        const int rsdb_more = d && hos_totk_heapdef_grow_rsdb(d, n, rsdb_more_kib(), &rsdb[0], &rsdb[1]);
        if (d && mod) hos_log("totk: heap: the HeapDef is a mod's");
        if (!env_on_or("HOS_TOTK_HEAP", 1)) {
            hos_log("totk: heap: the game's own HeapDef (HOS_TOTK_HEAP=0)");
        } else if (!d) {
            hos_log("totk: heap: %s could not be read: %s sizes", rel, mod ? "the mod's own" : "the game's own");
        } else if (!hos_totk_heapdef_grow(d, n, pw, ph, sw, sh, more, hos_totk_grass_blades_pct(q->grass_range), was, now, grass) &&
                   !actors_more && !rsdb_more) {
            hos_log("totk: heap: the game's own HeapDef for the %ux%u picture, scene %ux%u%s", pw, ph, sw, sh,
                    was[0] > 0 ? "" : " (its DynamicTextureAllocatorMem and Graphics sizes not found)");
            if (was[0] > 0) hos_log("totk: heap: DynamicTextureAllocatorMem %d KiB, Graphics %d KiB (none grown)", was[0], was[1]);
        } else {
            char dir[MAX_PATH], sub[MAX_PATH];
            if (game_dir(dir, sizeof dir)) {
                snprintf(sub, sizeof sub, "%scache", dir), CreateDirectoryA(sub, NULL);
                snprintf(sub, sizeof sub, "%scache/totk-heap", dir), CreateDirectoryA(sub, NULL);
                snprintf(sub, sizeof sub, "%scache/totk-heap/%ux%u-%ux%u", dir, pw, ph, sw, sh), CreateDirectoryA(sub, NULL);
                snprintf(path, sizeof path, "%s/%s", sub, strrchr(rel, '/') + 1);
                if (hos_zs_write(path, d, n)) result = 2;
                if (result == 2 && actors_more) InterlockedExchange(&actors_grown, 1);
            }
            hos_log("totk: heap: HeapDef for the %ux%u picture, scene %ux%u%s: DynamicTextureAllocatorMem %d -> %d KiB, "
                    "Graphics %d -> %d KiB%s", pw, ph, sw, sh, more ? " and the sun shadow map" : "", was[0], now[0], was[1],
                    now[1], result == 2 ? "" : " (the file could not be written: the game's own sizes)");
            if (rsdb_more) hos_log("totk: heap: RSDB %d -> %d KiB (room for the rows mods add)", rsdb[0], rsdb[1]);
            if (actors_more) hos_log("totk: heap: ActorInstanceHeap %d -> %d KiB (Draw distance)", actors[0], actors[1]);
            if (grass[1]) hos_log("totk: heap: the grass heap %d -> %d KiB (Grass distance)", grass[0], grass[1]);
            else if (q->grass_range > 100) hos_log("totk: heap: no grass heap in the HeapDef: a longer grass range may run out of memory");
        }
        free(d);
        InterlockedExchange(&state, result);
    }
    while (state == 1) Sleep(1);
    if (state != 2) return 0;
    snprintf(out, cap, "%s", path);
    return 1;
}
