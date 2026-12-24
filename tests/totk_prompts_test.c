/* tests/test_totk_prompts.py's program: host/prompts_totk.c over a folder that stands in for the RomFS (its .zs files kept
   unpacked), the made-up totk.bin and font beside it. Arguments: the folder, the face (HOS_PROMPT_*), the controls (BINDS
   numbers, comma separated), then what to ask: a RomFS key; `mod:<key>=<file>`; `common:<path>`; `put:<path>=<file>` (its
   bytes changed in place, written to <file>.out); `entry:<path>=<number>`. One line of answer each. */
#include "../host/prompts_totk.c"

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
int hos_mods_file(const char *rel, char *out, size_t cap) { (void)rel, (void)out, (void)cap; return 0; }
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

int main(int argc, char **argv) {
    root = argv[1], face_now = atoi(argv[2]);
    char *p = argv[3];
    for (int i = 0; i < BINDS; i++) binds_now[i] = (int)strtol(p, &p, 10), p += *p == ',';
    for (int i = 4; i < argc; i++) {
        char *a = argv[i], *eq = strchr(a, '='), out[MAX_PATH] = "";
        if (eq) *eq = 0;
        if (!strncmp(a, "entry:", 6)) {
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
