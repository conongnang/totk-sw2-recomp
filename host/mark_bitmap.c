/* (local) The pages the GPU can read, a bit each, for the lifted code's page marks (gen/rt/a64_config.h
   A64_MARK_BITMAP; the bitmap itself, a64_gpu_pages, is the game module's, defined in builder/rt/a64_rt.c beside the
   lifted stores that read it, and set here): a store marks its pages only if its first byte is on one (the page before each mapping counts as one). The renderer reads the marks of GPU pages
   only, and the game's GPU pools lie in the heap among its CPU data; a no-marks timing build ran the game's threads 2.2-2.7 ms a
   frame faster when moving (the chain run: that time is on the frame's critical path). A page's bit is set when a GPU mapping
   covering it is made (nvdrv.c map_add, at whatever GPU address), before the mapping counts, and is never cleared: a page once GPU memory is marked
   for good, the same as without the bitmap.
   (TotK NS2E) What was written before the mapping has no mark, so a page is reported written when it becomes the GPU's.
   The renderer does not always read a new pool's memory as it is then: it copies guest memory into VRAM in pieces larger
   than the pools (4 MB imports, a sparse mirror's 64 KB blocks), and a neighbour's pool may have had the piece copied
   before the game wrote there. TotK decodes a model's meshes with its own code and makes the pool over them afterwards:
   such a copy kept the old bytes until the game wrote the page again, and the model was drawn from them, wrong or not at
   all, with no line in the log (RX_VK_VERIFY_MIRRORS=1 finds them). HOS_POOL_MARK=0: no report, as before.
   16 MB of zeroed static data for the 512 GB window, only the heap's part ever touched (~210 KB). HOS_MARK_BITMAP_ALL=1 sets
   every bit at the start (host/game_module.c, when the module's table is taken): every store marks, as without the
   bitmap, plus the test's cost (the control of an A/B). */
#include "hos.h"
#ifndef LONGSHOT_ENV_H   /* (env_on: the switches' one rule) */
#include "../gpu/vk/compat/longshot_env.h"
#endif
#include <stdlib.h>
#include <string.h>

/* (the lifted code's marks index the table with no wrap: builder/crates/llvm/src/lib.rs `mark`) */
_Static_assert(A64_DIRTY_PAGES << 12 == HOS_GUEST_SPACE, "a bit for every page of guest memory");

/* the pages from `first` on whose bits (`fresh`, a byte of the bitmap's) have just been set: reported written */
static void fresh_written(uint64_t first, unsigned fresh) {
    while (fresh) {
        const int a = __builtin_ctz(fresh), n = __builtin_ctz(~(fresh >> a));
        HOS_WRITTEN(GP((first + (uint64_t)a) << 12), (size_t)n << 12);
        fresh &= ~(((1u << n) - 1) << a);
    }
}
static int pool_mark(void) {
    static int on = -1;
    int v = __atomic_load_n(&on, __ATOMIC_RELAXED);
    if (v < 0) {
        const char *e = getenv("HOS_POOL_MARK");
        __atomic_store_n(&on, v = !(e && env_value_off(e)), __ATOMIC_RELAXED);
    }
    return v;
}

void hos_gpu_pages_set(uint64_t guest, uint64_t size) {
    if (!size) return;
    const int mark = pool_mark();
    /* (and the page before: the lifted code tests a store's first byte only, and a store from there may cross into this one) */
    uint64_t p = guest >> 12 ? (guest >> 12) - 1 : 0;
    /* (a mapping's size comes from the game: one the table's size or more sets the whole table, which wraps) */
    if (size >= (A64_DIRTY_PAGES << 12)) {
        for (uint64_t i = 0; i < A64_DIRTY_PAGES / 8; i++) __atomic_store_n(&A64_GPU_PAGES[i], (uint8_t)0xFF, __ATOMIC_RELEASE);
        return;
    }
    const uint64_t end = (guest + size + 0xFFF) >> 12;
    /* (a byte of the bitmap at a time, each page's bit set before the page is reported: a store that found the bit clear
       wrote its bytes before the report, and one after it marks the page itself. The page before the mapping too: a later
       mapping of its own finds its bit set) */
    while (p < end) {
        const uint64_t first = p & ~7ull, last = first + 8 < end ? first + 8 : end;
        const unsigned bits = (0xFFu << (p - first)) & (0xFFu >> (first + 8 - last));
        const uint64_t i = first & (A64_DIRTY_PAGES - 1);
        const unsigned was = __atomic_fetch_or(&A64_GPU_PAGES[i >> 3], (uint8_t)bits, __ATOMIC_SEQ_CST);
        if (mark) fresh_written(i, bits & ~was);
        p = last;
    }
}
