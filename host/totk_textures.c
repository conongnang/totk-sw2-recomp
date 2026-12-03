/* TotK's textures: Switch 1 block-linear data in a Switch 2 game.

   The Switch 2 Edition ships its UI BNTX and its TexToGo world textures as the Switch 1 game built them: block linear in
   the Tegra X1's GOB. The Switch 2's GOB is the X1's with offset bits 5 and 6 exchanged, and the renderer reads and writes
   block-linear storage in the Switch 2 one (gpu/vk/texdecode/block_linear.cpp, texture_tiles.h, the native_tiling passes of
   gpu/vk/vk_texture.cpp). Read as Switch 2, each 128 bytes of Switch 1 data have their 32-byte runs at 32-63 and 64-95
   exchanged: blocky noise in the right colours, which is what every file texture showed (title logo and mural, the HUD's
   hearts, the opening's rocks).

   What TotK does (docs/totk/branch-textures.md, runs t1-t4): the game copies each file's texels into the texture's storage
   itself, never through packaged data, before nvnTextureInitialize for most textures and after it for some (storages still
   empty at Initialize). The UI's BNTX textures are made with nvnTextureBuilderSetPackagedTextureLayout (the bytes [log2
   block height, 0, 0, 0, 7, 0, 1, 0], the BNTX's two layout words; 0x4x for a 3D texture's block depth); the world's
   TexToGo textures, the title's mural among them, with no packaged layout at all. Both are flags IMAGE; render targets are
   COMPRESSIBLE. Nothing in a texture's description tells a Switch 1 one from another, and the console samples all of them
   right: TotK runs with every block-linear storage in the Switch 1 GOB (the sdk names an NvRm surface attribute
   ForceTegraRawSwizzling, which fits). The game's own code, the Switch 1 game's, then also finds the GPU's writes in the
   layout it expects when it reads a texture's storage itself.

   So every block-linear texture TotK makes gets nx_gob in its description (gpu/render/rx_nvn.h), and the renderer
   unswizzles, decodes and writes back its storage in the Switch 1 GOB. Nothing is converted in guest memory: whenever the
   game writes the texels, they are read in the layout it wrote them in. Images the GPU renders into are not affected; only
   what goes between them and guest memory is.

   HOS_TOTK_NX_GOB: 0 leaves every texture in the Switch 2 GOB, as before; 1 only those made with a packaged layout (the UI;
   the world's textures stay scrambled); 2 (the default for TotK) every block-linear one. Each distinct packaged layout is
   logged once; HOS_NVN_LOG_PACKAGED=1 logs every texture made with one, with which GOB its storage reads smoother in at
   Initialize (the sum of the differences between neighbouring 16-byte runs, rows and columns, over the first 16 KiB:
   natural images and their BC blocks change slowly, so the right order gives the smaller sum; ASTC blocks hardly tell). */
#include "hos.h"
#include "../gpu/render/rx_nvn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* ---- which GOB order the storage reads smoother in --------------------------------------------------------------- */
static uint32_t sad16(const uint8_t *a, const uint8_t *b) {
    uint32_t s = 0;
    for (int i = 0; i < 16; i++) s += (uint32_t)(a[i] > b[i] ? a[i] - b[i] : b[i] - a[i]);
    return s;
}
/* the 16-byte run of row r (0-3), column s (0-1) of a 128-byte run of a GOB, in either order */
static const uint8_t *run_at(const uint8_t *c, int r, int s, int nx) {
    return nx ? c + (r & 1) * 16 + s * 32 + (r >> 1) * 64 : c + s * 64 + r * 16;
}
/* the differences between neighbouring runs (three row pairs and four column pairs a 128 bytes) of the first `lim` bytes
   of the storage, read as Switch 1 (nx) and as Switch 2 (ounce); 0 when the storage cannot be read in one piece */
static int smoothness(uint64_t gpu, uint64_t size, uint64_t lim, uint64_t *nx, uint64_t *ounce) {
    *nx = *ounce = 0;
    const uint64_t n = (size < lim ? size : lim) & ~127ull;
    if (!n || nvn_gpu_contiguous(gpu, n) < n) return 0;
    const uint8_t *p = nvn_gpu_host(gpu);
    if (!p) return 0;
    for (uint64_t i = 0; i < n; i += 128)
        for (int o = 0; o < 2; o++) {
            uint64_t s = 0;
            for (int r = 0; r < 4; r++) {
                if (r < 3) s += sad16(run_at(p + i, r, 0, o), run_at(p + i, r + 1, 0, o)) +
                               sad16(run_at(p + i, r, 1, o), run_at(p + i, r + 1, 1, o));
                s += sad16(run_at(p + i, r, 0, o), run_at(p + i, r, 1, o));
            }
            if (o) *nx += s;
            else *ounce += s;
        }
    return 1;
}
/* 1: smoother as Switch 1, 2: as Switch 2, 0: no clear difference (within 10 %) */
static int verdict(uint64_t nx, uint64_t ounce) { return nx * 10 < ounce * 9 ? 1 : ounce * 10 < nx * 9 ? 2 : 0; }

/* ---- counts and the log --------------------------------------------------------------------------------------- */
static volatile LONG64 n_packaged, n_with_data, n_nx, n_score[4];
static int log_each(void) { static int v = -1; if (v < 0) v = env_on("HOS_NVN_LOG_PACKAGED"); return v; }
/* HOS_TOTK_NX_GOB: 0 no texture in the Switch 1 GOB, 1 those made with a packaged layout, 2 (TotK's default) every
   block-linear texture of TotK's; another game's are all Switch 2 */
static int nx_mode(void) {
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("HOS_TOTK_NX_GOB");
        v = !hos_game_is_totk() ? 0 : e && *e ? atoi(e) : 2;
    }
    return v;
}
/* once per distinct layout bytes, data kind and format (up to 64 lines) */
static int first_of_kind(const uint8_t layout[8], int data, int format) {
    static struct { uint8_t l[8]; int data, format; } seen[64];
    static LONG nseen;
    static SRWLOCK lock = SRWLOCK_INIT;
    int is_new = 0;
    AcquireSRWLockExclusive(&lock);
    LONG i;
    for (i = 0; i < nseen; i++)
        if (!memcmp(seen[i].l, layout, 8) && seen[i].data == data && seen[i].format == format) break;
    if (i == nseen && nseen < 64) {
        memcpy(seen[nseen].l, layout, 8);
        seen[nseen].data = data, seen[nseen].format = format;
        nseen++;
        is_new = 1;
    }
    ReleaseSRWLockExclusive(&lock);
    return is_new;
}
static void summary(LONG64 n) {
    if (n != 64 && n != 1024 && n != 8192 && n != 32768) return;
    hos_log("nvn: %lld textures made with a packaged layout or data: %lld with packaged data, %lld read in the Switch 1 GOB; "
            "of those scored, their storage smoother as Switch 1 %lld, as Switch 2 %lld, either %lld, empty %lld",
            (long long)n, (long long)n_with_data, (long long)n_nx, (long long)n_score[1], (long long)n_score[2],
            (long long)n_score[0], (long long)n_score[3]);
}

/* A texture made (host/nvn_native.c nvnTextureInitialize; its packaged data, from the guest address src, already copied
   into the storage at o->gpu). 1 when its storage is in the Switch 1 GOB: TotK's, block linear (not linear, buffer or
   multisample), and with HOS_TOTK_NX_GOB=1 made with a packaged layout. Textures with a packaged layout or data are logged */
int totk_texture_made(const nvn_tex *o, uint64_t src, const uint8_t layout[8], int has_layout) {
    static const uint8_t none[8];
    const nvn_texdesc *d = &o->d;
    const int tiled = !nvn_tex_is_linear(d) && d->target != NVN_TEXTURE_TARGET_BUFFER && d->samples <= 1;
    const int mode = nx_mode();
    const int nx = tiled && (mode >= 2 || (mode == 1 && has_layout));
    if (!src && !has_layout) return nx;
    const LONG64 n = InterlockedIncrement64(&n_packaged);
    if (src) InterlockedIncrement64(&n_with_data);
    if (nx) InterlockedIncrement64(&n_nx);
    const int each = log_each();
    uint64_t sx = 0, so = 0;
    const int scored = (each || n <= 64) && tiled && o->gpu && smoothness(o->gpu, o->L.size, 16384, &sx, &so);
    const int v = !scored ? 0 : !sx && !so ? 3 : verdict(sx, so);
    if (scored) InterlockedIncrement64(&n_score[v]);
    if (each || first_of_kind(has_layout ? layout : none, src != 0, d->format)) {
        static const char *const score[4] = {"as smooth either way", "smoother as Switch 1", "smoother as Switch 2", "empty"};
        char sc[96] = "";
        if (scored) snprintf(sc, sizeof sc, "; storage %s (%llu / %llu)", score[v], (unsigned long long)sx, (unsigned long long)so);
        hos_log("nvn: packaged texture %ux%ux%u levels %u format %#x target %d flags %#x size %#llx at %#llx: layout "
                "%02x %02x %02x %02x %02x %02x %02x %02x%s, data %s%s; read as Switch %d%s", d->width, d->height, d->depth,
                d->levels, d->format, d->target, d->flags, (unsigned long long)o->L.size, (unsigned long long)o->gpu,
                layout[0], layout[1], layout[2], layout[3], layout[4], layout[5], layout[6], layout[7],
                has_layout ? "" : " (none set)", !src ? "the game's" : nvn_gpu_guest(o->gpu) == src ? "in its own storage" : "copied in",
                tiled ? "" : ", not block linear", nx ? 1 : 2, sc);
    }
    summary(n);
    return nx;
}
