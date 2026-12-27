/* (TotK NS2E) The logical processors the threads a frame waits on are kept to on a hybrid CPU (Intel's, with P-cores and
   E-cores): those of the cores of the fastest kind, without the one kept for the render thread. An E-core runs a thread at
   about 60 % of a P-core's speed, and a frame is as late as its slowest such thread: the game's main thread and its
   Presentation Thread (host/hos_thread.c game_cpus) and the recorder thread (vk_replay.cpp's start hook).
   HOS_PCORE=0: Windows places them on any core but the render thread's, as before.

   After TotK Recomp's runtime/platform/win32.c plat_perf_core_setup (3a26046c; MIT, Copyright (c) 2026 Valiantsin Dzerakh):
   its rule, written anew over affinity masks. There the threads select CPU sets; here the game's threads already have a mask
   (they keep off the reserved core), and Windows takes a thread's mask before its CPU sets.
   C and C++: the host and the renderer read it. tests/test_reserved_core_mask.py */
#pragma once
#include <stdint.h>

/* may: the logical processors the thread may run on (0: not known); fast: those of the cores of the fastest kind (0: not
   known); reserved: the render thread's core (hos_reserved_cpus). 0: nothing to prefer, the thread stays as it is:
   - a CPU of one kind, or a thread kept to one kind already (the process's affinity decides then);
   - no core reserved, or not one of the fastest kind (HOS_RESERVE_CORE=0, HOS_RESERVE_CORE_MASK). hos_reserved_cpus keeps
     one of a hybrid CPU's only with 4 of the fastest kind or more, TotK Recomp's own limit: on 2 P-cores (an i5-1235U)
     these threads would crowd each other while the E-cores stand idle. */
static inline uint64_t frame_cpus(uint64_t may, uint64_t fast, uint64_t reserved) {
    if (!reserved || (reserved & ~fast) || !(may & ~fast)) return 0;
    return may & fast & ~reserved;
}
