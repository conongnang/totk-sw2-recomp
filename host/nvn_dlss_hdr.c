/* NVN 2's DLSS and window HDR procs, answered so that a game takes its path without them (the native NVN layer's
   nvn_native_proc looks here after its own table, host/nvn_native.c).

   DLSS. NVN 2 has its own DLSS: a network object (nvnDlssNetwork*, made from a builder at an output size), a parameters
   object (nvnDlssParameters*: input colour, depth, motion vectors, exposure, jitter, sub-rectangles) and
   nvnCommandBufferEvaluateDlss, which records the network's evaluation. Nothing here runs a network, so a game is told
   that none can be made: nvnDlssNetworkInitialize and nvnDlssNetworkResize answer false, the optimal-settings query
   answers false, and an evaluation records nothing. Without these the generic answer of a missing proc said 1 to
   nvnDlssNetworkInitialize (every *Initialize succeeds there), so a game that asked would have believed it had a network
   and evaluated it into an output nothing ever wrote. The first call of each is logged, with the caller.

   TotK's Switch 2 Edition (build 6fc84352) loads all 58 DLSS procs in its nvnLoadCProcs table (main 0x80c30000..
   0x80c37000) and calls none: no code in main reads any of their pointers, through the GOT or directly, and no run has
   logged a first call (docs/totk/branch-dlss.md). Its pointers are exported (pfnc_nvn*) for the Zelda Notes module, which
   the host does not load. A game that does call them would need the parameters object's layout read from its code
   before its inputs could go to the PC's upscaler (the renderer's temporal chain, gpu/vk/vk_temporal.h).

   Window HDR. nvnWindowBuilderSetColorSpace / GetColorSpace keep the colour space a builder was given (host-side, by the
   builder's guest address: the builder's 64 bytes are all nvn_win_builder's). The four metadata setters (the builder's
   and the window's content and display metadata) are accepted and their first call logged with the first words of
   what they were given; the layout of NVN 2's HDR metadata structures is not known here, so nothing is copied back by
   the four getters (they stay the generic missing proc, logged at their first call). TotK sets its HDR through nn::vi's
   layer metadata instead (host/nn_vi.c) and calls none of these. */
#include "hos.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define NVX(name) static void x_##name(Ctx *c, void *u_ __attribute__((unused)))

/* (the first call of a proc, logged once: its name and the caller) */
static void first_call(volatile LONG *seen, Ctx *c, const char *name, const char *what) {
    if (InterlockedExchange(seen, 1)) return;
    hos_log("nvn: %s: %s (x0 %#llx x1 %#llx x2 %#llx, lr %#llx)", name, what, (unsigned long long)c->x[0],
            (unsigned long long)c->x[1], (unsigned long long)c->x[2], (unsigned long long)c->x[30]);
}
#define FIRST(name, what) do { static volatile LONG seen_; first_call(&seen_, c, name, what); } while (0)

/* ---- DLSS: no network can be made ---- */
#define DLSS_NONE "answered that no DLSS network can be made here (the game keeps its own upscaler)"
NVX(nvnDlssNetworkInitialize) { FIRST("nvnDlssNetworkInitialize", DLSS_NONE); RET(0); }
NVX(nvnDlssNetworkResize) { FIRST("nvnDlssNetworkResize", DLSS_NONE); RET(0); }
NVX(nvnDlssNetworkFinalize) { FIRST("nvnDlssNetworkFinalize", "nothing to finalize"); }
NVX(nvnDlssNetworkBuilderGetOptimalSettings) { FIRST("nvnDlssNetworkBuilderGetOptimalSettings", DLSS_NONE); RET(0); }
NVX(nvnCommandBufferEvaluateDlss) {
    FIRST("nvnCommandBufferEvaluateDlss", "an evaluation of a network that was never made: nothing recorded");
}

/* ---- window HDR ---- */
/* (the colour space each builder was given, by its guest address: a few builders live at once at most) */
static struct { uint64_t builder; int32_t space; } spaces[16];
static SRWLOCK spaces_lock = SRWLOCK_INIT;
static unsigned spaces_next;

int nvn_window_builder_space(uint64_t builder) {
    int v = 0;   /* (NVN's default: the window's ordinary colour space) */
    AcquireSRWLockShared(&spaces_lock);
    for (unsigned i = 0; i < sizeof spaces / sizeof *spaces; i++)
        if (spaces[i].builder == builder && builder) v = spaces[i].space;
    ReleaseSRWLockShared(&spaces_lock);
    return v;
}
void nvn_window_builder_set_space(uint64_t builder, int32_t space) {
    if (!builder) return;
    AcquireSRWLockExclusive(&spaces_lock);
    unsigned i;
    for (i = 0; i < sizeof spaces / sizeof *spaces && spaces[i].builder != builder; i++) {}
    if (i == sizeof spaces / sizeof *spaces) i = spaces_next++ % (sizeof spaces / sizeof *spaces);
    spaces[i].builder = builder, spaces[i].space = space;
    ReleaseSRWLockExclusive(&spaces_lock);
}

NVX(nvnWindowBuilderSetColorSpace) {
    FIRST("nvnWindowBuilderSetColorSpace", "kept for the builder");
    nvn_window_builder_set_space(c->x[0], (int32_t)c->x[1]);
}
NVX(nvnWindowBuilderGetColorSpace) { RET((uint32_t)nvn_window_builder_space(c->x[0])); }

/* (a metadata setter: its first call logged with the first eight words it was given, read only inside guest memory) */
static void metadata_first(volatile LONG *seen, Ctx *c, const char *name) {
    if (InterlockedExchange(seen, 1)) return;
    const uint32_t *w = c->x[1] ? (const uint32_t *)hos_guest_range(c->x[1], 32) : NULL;
    char words[96] = "none";
    if (w)
        snprintf(words, sizeof words, "%08x %08x %08x %08x %08x %08x %08x %08x", w[0], w[1], w[2], w[3], w[4], w[5], w[6],
                 w[7]);
    hos_log("nvn: %s: accepted, not applied (the window's HDR metadata; its first words %s; x0 %#llx, lr %#llx)", name, words,
            (unsigned long long)c->x[0], (unsigned long long)c->x[30]);
}
#define META(name) NVX(name) { static volatile LONG seen_; metadata_first(&seen_, c, #name); }
META(nvnWindowBuilderSetHdrContentMetadata)
META(nvnWindowBuilderSetHdrDisplayMetadata)
META(nvnWindowSetHdrContentMetadata)
META(nvnWindowSetHdrDisplayMetadata)

typedef struct { const char *name; void (*fn)(Ctx *, void *); } nvn_extra_impl;
#define E(name) {#name, x_##name}
static const nvn_extra_impl extras[] = {
    E(nvnDlssNetworkInitialize),
    E(nvnDlssNetworkResize),
    E(nvnDlssNetworkFinalize),
    E(nvnDlssNetworkBuilderGetOptimalSettings),
    E(nvnCommandBufferEvaluateDlss),
    E(nvnWindowBuilderSetColorSpace),
    E(nvnWindowBuilderGetColorSpace),
    E(nvnWindowBuilderSetHdrContentMetadata),
    E(nvnWindowBuilderSetHdrDisplayMetadata),
    E(nvnWindowSetHdrContentMetadata),
    E(nvnWindowSetHdrDisplayMetadata),
};
/* This file's procs, for nvn_native_proc's table (n: how many) */
const void *nvn_dlss_hdr_procs(size_t *n) {
    *n = sizeof extras / sizeof *extras;
    return extras;
}
