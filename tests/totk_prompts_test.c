/* tests/test_totk_prompts.py's program: host/prompts_totk.c over a folder that stands in for the RomFS (its .zs files kept
   unpacked), the made-up totk.bin and font beside it. Arguments: the folder, the face (HOS_PROMPT_*), the controls (BINDS
   numbers, comma separated), then what to ask: a RomFS key; `mod:<key>=<file>`; `common:<path>`; `put:<path>=<file>` (its
   bytes changed in place, written to <file>.out); `entry:<path>=<number>`. One line of answer each. `live:<commands>` instead:
   the live part (host/totk_prompts_live.c) over an archive, a font manager and a layout as the game has them in memory: live()
   below. */
#include "../host/prompts_totk.c"
#define TOTK_PROMPTS_TEST
typedef struct { uint64_t x[32]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
#define ENTRY_HOOK_SYM(sym) int entry_sym_##sym(Ctx *c)
static size_t marked;
#define HOS_WRITTEN(p, n) ((void)(p), marked += (n))
static void hos_guest_copy(uint64_t a, const void *src, uint64_t n) { memcpy(GP(a), src, n); }
static uint8_t *arena;
static size_t arena_n;
static int hos_mem_region(uint64_t a, uint64_t n) {   /* (all the made-up guest memory is in the arena) */
    const uint64_t lo = (uint64_t)(uintptr_t)arena;
    return a >= lo && n <= arena_n && a - lo <= arena_n - n;
}
#include "../host/totk_prompts_live.c"
static int64_t now_ns = 1;
int64_t hos_now_ns(void) { return now_ns; }
/* (each button's code: its face, and its input or key) */
int game_prompts_font_shown(const uint8_t *otf, size_t n, int face, const int *bind, uint16_t *out) {
    (void)otf, (void)n;
    out[0] = (uint16_t)(0xf700 + 32 * face + (face == HOS_PROMPT_KEYBOARD ? bind[HOS_SW_N] : bind[0]));
    return 1;
}

static const char *root;
static int face_now, binds_now[BINDS];
const char *const hos_prompt_faces[HOS_PROMPT_N] = {"switch", "xbox", "ps4", "ps5", "steamdeck", "keyboard"};
const unsigned char hos_prompt_switch_pad[HOS_SW_N] = {1, 0, 3, 2, 7, 8, 9, 10, 15, 16, 6, 4, 13, 11, 14, 12};

void hos_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); fputc('\n', stderr); }
static const char *in(const char *rel) {
    static char p[2][1024];
    static int k;
    snprintf(p[k ^= 1], 1024, "%s/%s", root, rel);
    return p[k];
}
uint8_t *hos_zs_read_romfs(const char *rel, size_t *n, size_t limit) { (void)limit; return file_read(in(rel), n); }
uint8_t *hos_zs_decode(const uint8_t *z, size_t zn, size_t *n, size_t limit) {
    (void)limit;
    uint8_t *p = malloc(zn);
    memcpy(p, z, zn), *n = zn;
    return p;
}
uint64_t hos_zs_content_size(const char *path) { size_t n = 0; free(file_read(path, &n)); return n; }
uint64_t hos_zs_romfs_content_size(const char *rel) { return hos_zs_content_size(in(rel)); }
int hos_zs_write(const char *path, const uint8_t *d, size_t n) {
    FILE *f = fopen(path, "wb");
    const int ok = f && fwrite(d, 1, n, f) == n;
    if (f) fclose(f);
    hos_log("wrote %s", path);
    return ok;
}
int hos_romfs_list(const char *rel, HosRomfsVisit fn, void *arg) {
    (void)rel;
    fn(arg, "ResourceSizeTable.Product.143.Nin_NX_NVN.rsizetable.zs", 0, 1);
    fn(arg, "ResourceSizeTable.Product.143.Nin_Ounce_NVN2.rsizetable.zs", 0, 1);
    return 2;
}
/* (a mod's file: `mods/<path>` in the folder, where a test made one) */
int hos_mods_file(const char *rel, char *out, size_t cap) {
    snprintf(out, cap, "%s/mods/%s", root, rel);
    return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}
int hos_prompts_asset(const char *file, char *out, size_t cap) {
    snprintf(out, cap, "%s/prompts/%s", root, file);
    return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}
int hos_prompts_start(int *face, char *made, size_t cap) { *face = face_now; snprintf(made, cap, "%s/made/", root); return 1; }
void hos_prompts_current_binds(int *bind) { memcpy(bind, binds_now, sizeof binds_now); }
uint8_t *hos_prompts_font_bound(int face, const int *bind, long *n, uint32_t *key, int *bound) {   /* (bound: its face and A's input) */
    size_t size = 0;
    char path[MAX_PATH];
    uint8_t *b = hos_prompts_asset("External.bfotf", path, sizeof path) ? file_read(path, &size) : NULL;
    if (!b) return NULL;
    *n = (long)size, *key = 0x01020304, *bound = 16;
    b[8] = (uint8_t)face, b[9] = (uint8_t)bind[0];
    return b;
}

/* ---- the live part. The commands, a letter and its numbers each, one line of answer each:
     B        the Common archive as served, in memory; its layout built (the site) and made as the game makes it: panes with
              their names, places and textures
     O<kind>  the layouts built from here on are without the panes of this kind, as the game leaves out another language's
     F<f>,... another face and controls (the BINDS numbers after it)
     T<ns>    the time goes on so much, then the screens' frame (the site): whether the game's glyphs are asked anew
     C        the layout about to be calculated (the site)
     W<pane>  pane <pane>'s first value set, as an animation does
     A<code>  what the font is asked for, for this code, by each of the three functions
     V        the picture's first byte, the bytes marked, then each pane's: first float, origin, text's place, texture, dirty
     X        the picture in the archive written over by something else */
static uint64_t arena_at;
static uint8_t *take_guest(size_t n) {
    uint8_t *p = arena + arena_at;
    arena_at += (n + 15) & ~15ull;
    return p;
}
static void link_child(uint8_t *parent, uint8_t *child) {   /* (at the list's end: the head's word at +0 is the last) */
    uint64_t head = (uint64_t)(uintptr_t)(parent + 0x20), node = (uint64_t)(uintptr_t)(child + 8), last;
    memcpy(&last, GP(head), 8);
    memcpy(GP(node), &last, 8), memcpy(GP(node + 8), &head, 8);
    memcpy(GP(last + 8), &node, 8), memcpy(GP(head), &node, 8);
}
static uint8_t *new_pane(const char *name) {
    uint8_t *p = take_guest(0x180);
    const uint64_t head = (uint64_t)(uintptr_t)(p + 0x20);
    memset(p, 0, 0x180);
    memcpy(p + 0x20, &head, 8), memcpy(p + 0x28, &head, 8);
    memset(p + 0xb0, 0x5a, 25);   /* (the game ends a name with a zero and leaves the rest) */
    snprintf((char *)p + 0xb0, 25, "%s", name);
    return p;
}
static void live(const char *cmd) {
    static uint8_t *archive_now, *layout, *screens, *manager, *pane[64];
    static uint64_t texture_word[64];
    int without = -1;
    HosTotkPromptsPlan pl;
    char out[MAX_PATH];
    arena_n = 1 << 20, arena = calloc(1, arena_n);
    screens = take_guest(0x500), manager = take_guest(0x40);
    uint8_t *owner = take_guest(0x40);
    uint64_t v = (uint64_t)(uintptr_t)owner;
    memcpy(screens + 0x418, &v, 8), v = (uint64_t)(uintptr_t)manager, memcpy(owner + 0x38, &v, 8);
    if (!hos_totk_prompts_common("UI/LayoutArchive/Common.Product.140.Nin_Ounce_NVN2.blarc.zs", out, sizeof out)) {
        printf("off\n");
        return;
    }
    const int have = hos_totk_prompts_live_plan(&pl);
    for (const char *p = cmd; *p;) {
        char *end = (char *)p + 1;
        const char what = *p;
        Ctx c = {0};
        if (what == 'B') {
            size_t n = 0;
            uint8_t *d = file_read(out, &n);
            if (!archive_now) archive_now = take_guest(n), layout = take_guest(0x40);
            memcpy(archive_now, d, n);
            free(d);
            c.x[0] = (uint64_t)(uintptr_t)layout, c.x[3] = (uint64_t)(uintptr_t)(archive_now + (have ? pl.layout_at : 0));
            hos_site_totk_layout_build(&c);
            uint8_t *root = new_pane("RootPane"), *group = new_pane("N_Other");
            v = (uint64_t)(uintptr_t)root, memcpy(layout + 0x18, &v, 8);
            link_child(root, group);
            for (uint32_t i = 0; have && i < pl.npanes; i++) {
                const uint8_t *f = pl.panes + 176 * (size_t)i, *s = archive_now + rd32le(f + 24);
                pane[i] = new_pane((const char *)f);
                memcpy(pane[i] + 0x30, s + 0x2c, 32), pane[i][0x5b] = s[9], pane[i][0x5c] = 0x10;
                if (f[29] == 1) pane[i][0x116] = s[0x5c];
                if (f[29] == 2) {   /* (its material, one texture: its number here is the side it is of, as the file has it) */
                    uint8_t *m = take_guest(0x20), *t = take_guest(0x10);
                    texture_word[i] = (uint64_t)(uintptr_t)take_guest(16);
                    *(uint8_t *)GP(texture_word[i]) = s[9];
                    v = (uint64_t)(uintptr_t)m, memcpy(pane[i] + 0xd8, &v, 8);
                    m[0x10] = 1, v = (uint64_t)(uintptr_t)t, memcpy(m + 0x18, &v, 8);
                    memcpy(t + 8, &texture_word[i], 8);
                }
                if (f[29] != without) link_child(i & 1 ? group : root, pane[i]);
            }
            printf("built\n");
        } else if (what == 'O') {
            without = (int)strtol(end, &end, 10);
            printf("without\n");
        } else if (what == 'F') {
            int b[BINDS];
            const int f = (int)strtol(end, &end, 10);
            for (int i = 0; i < BINDS; i++) b[i] = *end == ',' ? (int)strtol(end + 1, &end, 10) : 0;
            if (have) hos_totk_prompts_live_set(f, b);
            printf("face %d\n", f);
        } else if (what == 'T') {
            now_ns += strtoll(end, &end, 10);
            c.x[0] = (uint64_t)(uintptr_t)screens;
            memset(manager + 0x38, 0, 8);
            hos_site_totk_font_frame(&c);
            printf("again %d%s\n", manager[0x38], manager[0x3e] ? ", every glyph dropped" : "");
        } else if (what == 'C') {
            c.x[2] = (uint64_t)(uintptr_t)layout;
            hos_site_totk_layout_calc(&c);
            printf("calculated\n");
        } else if (what == 'W') {
            const float moved = 777.0f;
            memcpy(pane[strtol(end, &end, 10)] + 0x30, &moved, 4);
            printf("moved\n");
        } else if (what == 'X') {
            memset(archive_now + rd32le(pl.targets), 'x', 4);
            printf("written over\n");
        } else if (what == 'A') {
            const uint64_t code = strtoull(end, &end, 16);
            Ctx a = {0}, b = {0}, g = {0}, key = {0};
            a.x[1] = b.x[5] = g.x[1] = key.x[1] = code;
            const int r = entry_sym__ZN2nn6fontll18ScalableFontEngine15CheckGlyphExistEj(&a) +
                          entry_sym__ZN2nn6fontll18ScalableFontEngine10GetAdvanceEPsS2_PiS3_jt(&b) +
                          entry_sym__ZN2nn6fontll18ScalableFontEngine15AcquireGlyphmapEjt(&g) + hos_site_totk_glyph(&key);
            Ctx kept = key;   /* (the code a glyph is kept by is the one it is drawn by later: the same again) */
            entry_sym__ZN2nn6fontll18ScalableFontEngine15AcquireGlyphmapEjt(&kept);
            printf("%llx%s\n", (unsigned long long)a.x[1], r || a.x[1] != b.x[5] || a.x[1] != g.x[1] || a.x[1] != key.x[1] || kept.x[1] != key.x[1] ? " apart" : "");
        } else if (what == 'V') {
            printf("%d %zu", archive_now[100], marked);
            for (uint32_t i = 0; have && i < pl.npanes; i++) {
                float x;
                uint64_t m, t = 0;
                memcpy(&x, pane[i] + 0x30, 4);
                memcpy(&m, pane[i] + 0xd8, 8);
                if (m) memcpy(&t, (uint8_t *)GP(m) + 0x18, 8), memcpy(&t, (uint8_t *)GP(t) + 8, 8);
                printf(" %g/%d/%d/%d/%d", x, pane[i][0x5b], pane[i][0x116], t ? *(uint8_t *)GP(t) : -1, pane[i][0x58] >> 4 & 1);
                pane[i][0x58] = 0;
            }
            printf("\n");
        }
        p = *end == ' ' ? end + 1 : end;
    }
}

int main(int argc, char **argv) {
    root = argv[1], face_now = atoi(argv[2]);
    char *p = argv[3];
    for (int i = 0; i < BINDS; i++) binds_now[i] = (int)strtol(p, &p, 10), p += *p == ',';
    for (int i = 4; i < argc; i++) {
        char *a = argv[i], *eq = strchr(a, '='), out[MAX_PATH] = "";
        if (eq) *eq = 0;
        if (!strncmp(a, "live:", 5)) {
            live(a + 5);
        } else if (!strncmp(a, "entry:", 6)) {
            printf("%u\n", hos_totk_prompts_entry(a + 6, (uint32_t)atoi(eq + 1)));
        } else if (!strncmp(a, "put:", 4)) {
            size_t n = 0;
            uint8_t *d = file_read(eq + 1, &n);
            hos_totk_prompts_common_put(a + 4, d, n);
            snprintf(out, sizeof out, "%s.out", eq + 1);
            printf("%d\n", hos_zs_write(out, d, n));
            free(d);
        } else {
            const int r = !strncmp(a, "common:", 7) ? hos_totk_prompts_common(a + 7, out, sizeof out)
                        : !strncmp(a, "mod:", 4) ? hos_totk_prompts_romfs(a + 4, eq + 1, out, sizeof out)
                        : hos_totk_prompts_romfs(a, NULL, out, sizeof out);
            printf("%s\n", r ? out : "-");
        }
    }
    return 0;
}
