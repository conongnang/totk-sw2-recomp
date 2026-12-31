/* (totk) Tears of the Kingdom's button prompts: the game's icons made those of the controller in use, for the player's controls.
   host/prompts.c chooses the face (the Button prompts row) and reads the controls; this file serves the game's own files changed:
   - each font archive (Font/Font*.bfarc.zs): its button font replaced by the build's, every face's icons
     (prompts/External.bfotf), each Switch button's code pointed at the icon of the pad input or key bound to it;
   - the Common layout archive: the action prompt's button images and the letters round them (host/totk_layout.c asks, as it
     serves that archive for the picture's shape too);
   - each language's messages (Mals/): the same letters, which the game sets over the layout's;
   - the resource size table: the font archives' entries raised by what they grew, or the game stops as it loads one.
   What goes where is prompts/totk.bin (builder/crates/build-assets/src/prompts/totk.rs Plan::bytes: the format), with what
   the game has in each place: a place that holds anything else is left alone, so another version or dump keeps the game's icons.
   A mod's own font or message archive gets the same (arc_* below: found in it by what it holds, as its places are its own), when
   it still has the game's button font, or the game's four letters: a translation brings both. One that has not, and a mod's
   layout archive, is served as it is. The files made go to cache/prompts/, kept until the face, the
   controls or the build change. Nothing changes with the Switch's face on the default controls, or without totk.bin.

   A new face or new controls while the game runs: host/totk_prompts_live.c changes what the game has loaded. With it
   (HOS_TOTK_PROMPTS_LIVE, on unless 0) the files are served for the Switch's face on the default controls too, and the diamond's
   letters are codes of their own (LETTER_CODE), which that file has the game's font look up as the letters shown now.

   HOS_TOTK_PROMPTS=0: the game's own icons.

   tests/test_totk_prompts.py compiles this file over a made-up game. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "prompts_parts.h"
#include "prompts_totk.h"
#include "restbl.h"
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

uint8_t *hos_zs_read_romfs(const char *rel, size_t *n, size_t limit);   /* zs.c */
uint8_t *hos_zs_decode(const uint8_t *z, size_t zn, size_t *n, size_t limit);
uint64_t hos_zs_content_size(const char *path);
int hos_zs_write(const char *path, const uint8_t *data, size_t n);

#define NONE 0xffffu              /* totk.bin: no image, no letter */
#define SHOWS_STICK_UP 0x100u     /* an image's: the left stick tilted up, the left stick (else a Switch button) */
#define SHOWS_STICK 0x101u
#define FOLLOW_SIZE HOS_TOTK_FOLLOW_SIZE
#define FOLLOW_AT HOS_TOTK_FOLLOW_AT
#define FOLLOW_BUTTON HOS_TOTK_FOLLOW_BUTTON
#define FONTS_MAX 8
#define MESSAGES_MAX 32
#define LARGEST (256u << 20)      /* the largest of the archives unpacked is 48 MB */
#define TABLE_PATH "system/resource/resourcesizetable."

/* ---- totk.bin read */
typedef struct { const char *rel; uint32_t len; } Name;   /* (not NUL-ended) */
typedef struct { Name name; uint32_t size, nletters; const uint8_t *letters; } Messages;
typedef struct { Name name; uint32_t size, node, at, len; uint64_t hash; } Font;
typedef struct {
    uint8_t *bytes;
    size_t n;
    uint64_t hash;
    const uint8_t *images, *letters, *key_images, *key_letters;   /* (u16 each) */
    uint32_t move_image;
    Name common;
    uint32_t common_size, ntargets, nletters, ndiamond, nmessages, nfonts, npictures, picture;
    const uint8_t *targets, *common_letters, *diamond, *pictures;
    const uint8_t *own, *panes;   /* (each target's own picture; the diamond's panes: FOLLOW_SIZE each) */
    uint32_t layout_at, layout_len, npanes;
    Messages messages[MESSAGES_MAX];
    Font fonts[FONTS_MAX];
} Plan;

static uint32_t half(const uint8_t *table, size_t i) { return table[2 * i] | table[2 * i + 1] << 8; }
static uint64_t rd64le(const uint8_t *p) { return rd32le(p) | (uint64_t)rd32le(p + 4) << 32; }
static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001b3ull;
    return h;
}
#define FNV 0xcbf29ce484222325ull

typedef struct { const uint8_t *p; size_t n, at; int ok; } Reader;
static const uint8_t *take(Reader *r, uint64_t n) {   /* the next n bytes; NULL (and not ok from then on) past the end */
    if (!r->ok || n > r->n - r->at) return r->ok = 0, NULL;
    const uint8_t *p = r->p + r->at;
    r->at += (size_t)n;
    return p;
}
static uint32_t word(Reader *r) { const uint8_t *p = take(r, 4); return p ? rd32le(p) : 0; }
static Name name(Reader *r) {
    Name s = {NULL, word(r)};
    s.rel = (const char *)take(r, ((uint64_t)s.len + 3) & ~3ull);
    if (!s.len || s.len >= 200) r->ok = 0;
    return s;
}
/* a list of count places in a file of size bytes, each `entry` bytes long and starting with its u32 place, `len` bytes there */
static const uint8_t *places(Reader *r, uint32_t *count, uint32_t entry, uint32_t size, uint32_t len) {
    *count = word(r);
    const uint8_t *p = take(r, (uint64_t)*count * entry);
    for (uint32_t i = 0; r->ok && i < *count; i++)
        if (size < len || rd32le(p + (size_t)i * entry) > size - len) r->ok = 0;
    return p;
}

/* the plan in bytes (owned by *p from then on); 0 when they are not a whole one this reads */
static int plan_parse(Plan *p, uint8_t *bytes, size_t n) {
    memset(p, 0, sizeof *p);
    if (n < 24 || memcmp(bytes, "HPTK", 4) || rd32le(bytes + 4) != 4 || rd32le(bytes + 8) != n ||
        rd32le(bytes + 12) != HOS_PROMPT_N || rd32le(bytes + 16) != HOS_PAD_ART_N) return 0;
    Reader r = {bytes, n, 20, 1};
    p->images = take(&r, 2 * HOS_PROMPT_N * HOS_PAD_ART_N);
    p->letters = take(&r, 2 * HOS_PROMPT_N * HOS_PAD_ART_N);
    p->key_images = take(&r, 512);
    p->key_letters = take(&r, 512);
    p->move_image = word(&r) & 0xffff;
    p->common = name(&r);
    p->common_size = word(&r);
    const size_t targets_at = r.at;
    p->targets = places(&r, &p->ntargets, 16, p->common_size, 0);
    p->common_letters = places(&r, &p->nletters, 8, p->common_size, 2);
    p->diamond = places(&r, &p->ndiamond, 8, p->common_size, 1);
    if ((p->nmessages = word(&r)) > MESSAGES_MAX) return 0;
    for (uint32_t i = 0; r.ok && i < p->nmessages; i++) {
        Messages *m = &p->messages[i];
        m->name = name(&r), m->size = word(&r);
        m->letters = places(&r, &m->nletters, 8, m->size, 2);
    }
    if ((p->nfonts = word(&r)) > FONTS_MAX) return 0;
    for (uint32_t i = 0; r.ok && i < p->nfonts; i++) {
        Font *f = &p->fonts[i];
        f->name = name(&r), f->size = word(&r), f->node = word(&r), f->at = word(&r), f->len = word(&r);
        const uint8_t *h = take(&r, 8);
        f->hash = h ? rd64le(h) : 0;
        if (f->at > f->size || f->len > f->size - f->at || f->node < 0x20 || f->node > f->size || f->size - f->node < 16) r.ok = 0;
    }
    p->own = take(&r, 4 * (uint64_t)p->ntargets);
    p->layout_at = word(&r), p->layout_len = word(&r), p->npanes = word(&r);
    p->panes = take(&r, (uint64_t)p->npanes * FOLLOW_SIZE);
    if (p->layout_at > p->common_size || p->layout_len > p->common_size - p->layout_at) return 0;
    for (uint32_t i = 0; r.ok && i < p->npanes; i++) {   /* (each section's fixed part inside the layout) */
        const uint8_t *f = p->panes + (size_t)i * FOLLOW_SIZE;
        const uint32_t at = rd32le(f + FOLLOW_AT);
        if (at < p->layout_at || p->layout_len < 0x60 || at - p->layout_at > p->layout_len - 0x60 || f[FOLLOW_BUTTON] > 3) return 0;
    }
    p->npictures = word(&r), p->picture = word(&r);
    p->pictures = take(&r, (uint64_t)p->npictures * p->picture);
    if (!r.ok || r.at != n || !p->picture) return 0;
    for (uint32_t i = 0; i < p->ntargets; i++)
        if (rd32le(p->own + 4 * (size_t)i) >= p->npictures) return 0;
    r.at = targets_at;   /* (again, now the pictures' size is known: each image inside the archive) */
    places(&r, &p->ntargets, 16, p->common_size, p->picture);
    if (!r.ok) return 0;
    p->bytes = bytes, p->n = n, p->hash = fnv(FNV, bytes, n);
    return 1;
}

static int same(Name a, const char *rel) {   /* (rel in any case) */
    return strlen(rel) == a.len && !_strnicmp(a.rel, rel, a.len);
}

/* ---- what this start shows */
static struct {
    Plan plan;
    uint8_t *font;         /* External.bfotf bound to the controls (encrypted again), its length */
    uint32_t nfont;
    int face, bind[BINDS];
    char made[MAX_PATH];   /* cache/prompts/, with its separator */
    uint64_t hash;         /* of all that chooses the files */
    int live;              /* the icons change while the game runs (host/totk_prompts_live.c) */
    uint8_t *otf;          /* (live) the font as bound, decrypted, behind its header: what has a glyph */
    size_t notf;
} now;
static int ready;          /* now is what the files are made for: something changes */
static SRWLOCK files_lock = SRWLOCK_INIT;   /* one file made at a time */

static uint8_t *file_read(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = size > 0 && size < (64 << 20) ? malloc((size_t)size) : NULL;
    if (p && fread(p, 1, (size_t)size, f) != (size_t)size) free(p), p = NULL;
    fclose(f);
    *n = p ? (size_t)size : 0;
    return p;
}

/* prompts/totk.bin of the game folder's assets, read once; NULL without one (or with one this does not read) */
static Plan *plan_read(void) {
    static SRWLOCK lock = SRWLOCK_INIT;
    static int state;   /* 1 read, 2 none */
    AcquireSRWLockExclusive(&lock);
    if (!state) {
        char path[MAX_PATH];
        size_t n = 0;
        state = 2;
        if (hos_prompts_asset("totk.bin", path, sizeof path)) {
            uint8_t *b = file_read(path, &n);
            if (b && plan_parse(&now.plan, b, n)) state = 1;
            else if (b) free(b), hos_log("prompts: %s is not one this reads: the game's own icons", path);
        }
    }
    const int s = state;
    ReleaseSRWLockExclusive(&lock);
    return s == 1 ? &now.plan : NULL;
}

/* whether the pad input Switch button b shows, by these controls (an unbound one or a paddle: its default's) */
static int pad_of(const int *bind, int b) {
    return bind[b] >= 0 && bind[b] < HOS_PAD_ART_N ? bind[b] : hos_prompt_switch_pad[b];
}
static int key_of(const int *bind, int b) {
    const int k = bind[HOS_SW_N + b];
    return k > 0 && k < 256 ? k : 0;
}

/* a table's entry for Switch button b on this face and these controls: its key's on the keyboard, else its pad input's */
static uint32_t shown(int face, const int *bind, int b, const uint8_t *by_pad, const uint8_t *by_key) {
    if (face == HOS_PROMPT_KEYBOARD) {
        const uint32_t v = half(by_key, (size_t)key_of(bind, b));
        if (v != NONE) return v;
    }
    return half(by_pad, (size_t)face * HOS_PAD_ART_N + (size_t)pad_of(bind, b));
}

static void start(void) {   /* (once, by on(): the face and the controls are the start's) */
    if (!env_on_or("HOS_TOTK_PROMPTS", 1)) { hos_log("prompts: the game's own icons (HOS_TOTK_PROMPTS=0)"); return; }
    Plan *p = plan_read();
    if (!p || !hos_prompts_start(&now.face, now.made, sizeof now.made)) return;
    hos_prompts_current_binds(now.bind);
    now.live = env_on_or("HOS_TOTK_PROMPTS_LIVE", 1);
    if (now.face == HOS_PROMPT_SWITCH && !now.live) {
        int own = 1;
        for (int b = 0; b < HOS_SW_N; b++) own &= pad_of(now.bind, b) == hos_prompt_switch_pad[b];
        if (own) { hos_log("prompts: the Switch's icons on the default controls: the game's own files"); return; }
    }
    uint32_t key = 0;
    int bound = 0;
    long n = 0;
    now.font = hos_prompts_font_bound(now.face, now.bind, &n, &key, &bound);
    if (!now.font) return;
    if (now.live) {
        now.notf = (size_t)n - 8;
        now.otf = malloc(now.notf);
        if (now.otf) memcpy(now.otf, now.font + 8, now.notf);
        else now.live = 0;
    }
    for (long i = 8; i < n; i += 4) wr32le(now.font + i, rd32le(now.font + i) ^ key);
    now.nfont = (uint32_t)n;
    now.hash = fnv(fnv(fnv(p->hash, now.font, now.nfont), &now.face, sizeof now.face), now.bind, sizeof now.bind);
    if (now.live) now.hash = fnv(now.hash, "live", 4);   /* (other letters in the files) */
    if (now.live) hos_totk_prompts_live_set(now.face, now.bind);   /* (before the game reads a text) */
    ready = 1;
    hos_log("prompts: %s icons, %d buttons on these %s", hos_prompt_faces[now.face], bound,
            now.face == HOS_PROMPT_KEYBOARD ? "keys" : "pad's controls");
}
/* (a lock and a flag, as plan_read has them: Linux builds have no InitOnceExecuteOnce, host/posix/windows.h) */
static int on(void) {
    static SRWLOCK lock = SRWLOCK_INIT;
    static int started;
    AcquireSRWLockExclusive(&lock);
    if (!started) start(), started = 1;
    ReleaseSRWLockExclusive(&lock);
    return ready;
}

/* ---- the files changed */

/* the letters of the diamond in a file (d, n bytes; places: totk.bin's, each a place and its Switch button) made this face's; how
   many. One that does not hold the game's own letter stays */
static int put_letters(const Plan *p, int face, const int *bind, uint8_t *d, size_t n, const uint8_t *at, uint32_t count) {
    int done = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t o = rd32le(at + 8 * i), b = rd32le(at + 8 * i + 4);
        if (b > HOS_SW_Y || (size_t)o + 2 > n || d[o] != "ABXY"[b] || d[o + 1]) continue;
        const uint32_t c = now.live ? HOS_TOTK_LETTER_CODE + b : shown(face, bind, (int)b, p->letters, p->key_letters);
        if (c == NONE) continue;
        d[o] = (uint8_t)c, d[o + 1] = (uint8_t)(c >> 8), done++;
    }
    return done;
}

/* the picture an image shows, NONE the game's own */
static uint32_t picture_of(const Plan *p, int face, const int *bind, uint32_t shows) {
    const int *move = bind + BUTTON_BINDS;
    if (shows < HOS_SW_N) {
        /* (the Switch's face on a button's own input: the game's own image) */
        if (face == HOS_PROMPT_SWITCH && pad_of(bind, (int)shows) == hos_prompt_switch_pad[shows]) return NONE;
        return shown(face, bind, (int)shows, p->images, p->key_images);
    }
    if (face != HOS_PROMPT_KEYBOARD) return NONE;   /* (a stick is one on any pad) */
    if (shows == SHOWS_STICK_UP) return move[0] > 0 && move[0] < 256 ? half(p->key_images, (size_t)move[0]) : NONE;
    /* (the picture of all four is W A S D's) */
    return shows == SHOWS_STICK && move[0] == 'W' && move[1] == 'S' && move[2] == 'A' && move[3] == 'D' ? p->move_image : NONE;
}

/* the side of the diamond each of A, B, X and Y is on by these controls (0 right, 1 bottom, 2 top, 3 left: where the Switch has
   A, B, X and Y), each on another: one that is on no face button keeps its Switch side, or takes one left over */
static void pad_sides(const int *bind, int side[4]) {
    static const int button[4] = {HOS_SW_A, HOS_SW_B, HOS_SW_X, HOS_SW_Y};
    static const int input[4] = {HOS_PAD_EAST, HOS_PAD_SOUTH, HOS_PAD_NORTH, HOS_PAD_WEST};
    int taken = 0;
    for (int i = 0; i < 4; i++) {
        side[i] = -1;
        for (int s = 0; s < 4; s++)
            if (bind[button[i]] == input[s] && !(taken >> s & 1)) side[i] = s, taken |= 1 << s;
    }
    for (int i = 0; i < 4; i++)
        if (side[i] < 0 && !(taken >> i & 1)) side[i] = i, taken |= 1 << i;
    for (int i = 0; i < 4; i++)
        for (int s = 0; s < 4 && side[i] < 0; s++)
            if (!(taken >> s & 1)) side[i] = s, taken |= 1 << s;
}

/* the same for a face: the keyboard's diamond is the Switch's */
static void diamond_sides(int face, const int *bind, int side[4]) {
    if (face != HOS_PROMPT_KEYBOARD) pad_sides(bind, side);
    else for (int i = 0; i < 4; i++) side[i] = i;
}

/* the diamond of the Common archive (d) with each button on its side; whether any of it moved. One that holds another byte
   anywhere stays as it is: it is not the one the build read */
static int diamond_put(const Plan *p, uint8_t *d, const int side[4]) {
    int done = 0;
    for (uint32_t i = 0; i < p->ndiamond; i++)
        if (d[rd32le(p->diamond + 8 * i)] != p->diamond[8 * i + 4]) return 0;
    for (uint32_t i = 0; i < p->ndiamond; i++) {
        const uint8_t *t = p->diamond + 8 * i;   /* (its place, the byte there, the new one, which button's on which side) */
        if (t[6] < 4 && side[t[6]] == t[7]) d[rd32le(t)] = t[5], done = 1;
    }
    return done;
}

/* the Common archive (d, n bytes unpacked) with this face's images and letters and, for a pad, each button on its side of the
   diamond; how many places changed, -1 when it is not the archive the build read */
static int common_put(const Plan *p, int face, const int *bind, uint8_t *d, size_t n) {
    if (n != p->common_size) return -1;
    int done = 0;
    for (uint32_t i = 0; i < p->ntargets; i++) {
        const uint8_t *t = p->targets + 16 * i;
        const uint32_t o = rd32le(t), pic = picture_of(p, face, bind, rd32le(t + 4));
        if (pic >= p->npictures || fnv(FNV, d + o, p->picture) != rd64le(t + 8)) continue;
        memcpy(d + o, p->pictures + (size_t)pic * p->picture, p->picture), done++;
    }
    done += put_letters(p, face, bind, d, n, p->common_letters, p->nletters);
    int side[4];
    diamond_sides(face, bind, side);
    return done + diamond_put(p, d, side);
}

/* a font archive's bytes once its button font is one of nfont bytes: that font after everything else */
static uint32_t font_size(const Font *f, uint32_t nfont) { return ((f->size + 0xff) & ~0xffu) + nfont; }

/* the font archive (d, f->size bytes, with room for font_size) with its button font replaced; 0 when it is not the one the build
   read. The old font's bytes stay where they are: nothing names them */
static int font_put(const Font *f, uint8_t *d, const uint8_t *font, uint32_t nfont) {
    uint8_t *node = d + f->node;
    const uint32_t data = rd32le(d + 12), at = (f->size + 0xff) & ~0xffu;
    if (memcmp(d, "SARC", 4) || rd32le(d + 8) != f->size || data > f->at || rd32le(node + 8) != f->at - data ||
        rd32le(node + 12) != f->at - data + f->len || fnv(FNV, d + f->at, f->len) != f->hash) return 0;
    memset(d + f->size, 0, at - f->size);
    memcpy(d + at, font, nfont);
    wr32le(node + 8, at - data), wr32le(node + 12, at - data + nfont);
    wr32le(d + 8, at + nfont);
    return 1;
}

/* ---- a mod's archive: the same file with other things in it, so its places are looked for */

typedef struct { const uint8_t *node, *data; const char *name; uint32_t len; } Member;
/* a SARC's member i (0: past the last, or not one this reads) */
static int arc_member(const uint8_t *d, size_t n, uint32_t i, Member *m) {
    if (n < 0x20 || memcmp(d, "SARC", 4) || memcmp(d + 0x14, "SFAT", 4)) return 0;
    const uint32_t count = d[0x1a] | d[0x1b] << 8, data = rd32le(d + 12);
    const size_t names = 0x20 + 16 * (size_t)count + 8;
    if (i >= count || names > n || data > n) return 0;
    m->node = d + 0x20 + 16 * (size_t)i;
    const uint32_t start = rd32le(m->node + 8), end = rd32le(m->node + 12);
    const size_t at = names + 4 * (size_t)(rd32le(m->node + 4) & 0xffffff);
    if (end < start || end > n - data || at >= n || !memchr(d + at, 0, n - at)) return 0;
    m->data = d + data + start, m->len = end - start, m->name = (const char *)d + at;
    return 1;
}

/* the font archive f of the game's as a mod has it (d, n bytes): where the game's own button font is in it; 0 when it has another */
static int font_in(const Font *f, const uint8_t *d, size_t n, Font *in) {
    Member m;
    for (uint32_t i = 0; arc_member(d, n, i, &m); i++) {
        if (m.len != f->len || fnv(FNV, m.data, m.len) != f->hash) continue;
        *in = *f, in->size = (uint32_t)n, in->node = (uint32_t)(m.node - d), in->at = (uint32_t)(m.data - d);
        return 1;
    }
    return 0;
}

/* a message file's section by its magic: its bytes and size; NULL without it */
static const uint8_t *msbt_part(const uint8_t *d, uint32_t n, const char *magic, uint32_t *size) {
    if (n < 0x20 || memcmp(d, "MsgStdBn", 8)) return NULL;
    uint32_t at = 0x20;
    for (int left = d[14] | d[15] << 8; left > 0 && at + 16 <= n; left--) {
        *size = rd32le(d + at + 4);
        if (*size > n - at - 16) return NULL;
        if (!memcmp(d + at, magic, 4)) return d + at + 16;
        at += (16 + *size + 15) & ~15u;
    }
    return NULL;
}
/* text i of a TXT2 section: its bytes, its length; NULL past the last */
static const uint8_t *msbt_text(const uint8_t *t, uint32_t size, uint32_t i, uint32_t *len) {
    const uint32_t count = size >= 4 ? rd32le(t) : 0;
    if (i >= count || count > (size - 4) / 4) return NULL;
    const uint32_t a = rd32le(t + 4 + 4 * i), b = i + 1 < count ? rd32le(t + 8 + 4 * i) : size;
    if (a > b || b > size) return NULL;
    *len = b - a;
    return t + a;
}
/* the label (its length byte first) of text i in an LBL1 section, or (i NONE_TEXT) the text the label `want` names, into *found */
#define NONE_TEXT 0xffffffffu
static const uint8_t *msbt_label(const uint8_t *l, uint32_t size, uint32_t i, const uint8_t *want, uint32_t *found) {
    const uint32_t slots = size >= 4 ? rd32le(l) : 0;
    if (slots > (size - 4) / 8) return NULL;
    for (uint32_t s = 0; s < slots; s++) {
        uint32_t at = rd32le(l + 8 + 8 * s);
        for (uint32_t k = rd32le(l + 4 + 8 * s); k; k--) {
            if (at >= size || size - at < l[at] + 5u) return NULL;
            const uint32_t text = rd32le(l + at + 1 + l[at]);
            if (i == NONE_TEXT ? l[at] == want[0] && !memcmp(l + at, want, 1u + want[0]) : text == i) {
                if (found) *found = text;
                return l + at;
            }
            at += l[at] + 5u;
        }
    }
    return NULL;
}

/* the place in a mod's message archive (d, n bytes) of what the game's (g, gn bytes) has at `at`: the text of the same label in the
   same file, when it is the game's; 0 when it is not there */
static uint32_t text_place(const uint8_t *g, size_t gn, const uint8_t *d, size_t n, uint32_t at) {
    Member a, b;
    for (uint32_t i = 0; arc_member(g, gn, i, &a); i++) {
        if (g + at < a.data || g + at >= a.data + a.len) continue;
        for (uint32_t k = 0; arc_member(d, n, k, &b); k++) {
            if (strcmp(a.name, b.name)) continue;
            uint32_t gt = 0, gl = 0, dt = 0, dl = 0, len = 0, theirs = 0, text = 0;
            const uint8_t *gtxt = msbt_part(a.data, a.len, "TXT2", &gt), *glbl = msbt_part(a.data, a.len, "LBL1", &gl);
            const uint8_t *dtxt = msbt_part(b.data, b.len, "TXT2", &dt), *dlbl = msbt_part(b.data, b.len, "LBL1", &dl);
            if (!gtxt || !glbl || !dtxt || !dlbl) return 0;
            const uint8_t *t;
            for (uint32_t j = 0; (t = msbt_text(gtxt, gt, j, &len)); j++) {
                if (g + at < t || g + at >= t + len) continue;
                const uint8_t *label = msbt_label(glbl, gl, j, NULL, NULL);
                if (!label || !msbt_label(dlbl, dl, NONE_TEXT, label, &text)) return 0;
                const uint8_t *mine = msbt_text(dtxt, dt, text, &theirs);
                return mine && theirs == len && !memcmp(mine, t, len) ? (uint32_t)(mine - d) + (uint32_t)(g + at - t) : 0;
            }
            return 0;
        }
        return 0;
    }
    return 0;
}

/* the letters of a mod's message archive (m: the game's own) made this face's; how many */
static int put_letters_mod(const Messages *m, uint8_t *d, size_t n) {
    char rel[256];
    size_t gn = 0;
    snprintf(rel, sizeof rel, "%.*s", (int)m->name.len, m->name.rel);
    uint8_t *g = hos_zs_read_romfs(rel, &gn, LARGEST), *at = malloc(8 * (size_t)m->nletters + 1);
    uint32_t count = 0;
    for (uint32_t i = 0; g && at && gn == m->size && i < m->nletters; i++) {
        const uint32_t to = text_place(g, gn, d, n, rd32le(m->letters + 8 * i));
        if (to) wr32le(at + 8 * count, to), memcpy(at + 8 * count++ + 4, m->letters + 8 * i + 4, 4);
    }
    const int done = at ? put_letters(&now.plan, now.face, now.bind, d, n, at, count) : 0;
    free(g), free(at);
    return done;
}

/* ---- served */

/* cache/prompts/<rel's file name> into out; its key's path into key. 0 when they are too long: cut, the key's could be the
   file's own */
static int made_paths(const char *rel, char *out, size_t cap, char *key, size_t key_cap) {
    const char *slash = strrchr(rel, '/');
    return snprintf(out, cap, "%s%s", now.made, slash ? slash + 1 : rel) < (int)cap &&
           snprintf(key, key_cap, "%s%s.key", now.made, slash ? slash + 1 : rel) < (int)key_cap;
}

/* whether the file at path was made for what this start shows (its key) and is whole (size bytes unpacked) */
static int made_already(const char *path, const char *key, uint64_t hash, uint64_t size) {
    char have[32] = "", want[32];
    FILE *f = fopen(key, "r");
    if (!f) return 0;
    if (!fgets(have, sizeof have, f)) have[0] = 0;
    fclose(f);
    snprintf(want, sizeof want, "%016llx", (unsigned long long)hash);
    return !strcmp(have, want) && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && hos_zs_content_size(path) == size;
}
static int made_write(const char *path, const char *key, uint64_t hash, const uint8_t *d, size_t n) {
    remove(key);   /* (a stop from here on leaves no key: made again at the next start) */
    if (!hos_zs_write(path, d, n)) return 0;
    FILE *f = fopen(key, "w");
    if (f) fprintf(f, "%016llx", (unsigned long long)hash), fclose(f);   /* (without it: made again at the next start) */
    return 1;
}

/* A mod's archive (the host file mod) with the prompts in it, made into cache/prompts/mod-<its name>: a font archive's button font
   (f) or a message archive's letters (m) as the game's own have them. 0 when it has not the game's, or cannot be made: it is
   served as it is */
static int make_mod(const Font *f, const Messages *m, const char *mod, char *out, size_t cap) {
    const Name nm = f ? f->name : m->name;
    char rel[256], file[256 + 8], key[MAX_PATH];
    snprintf(rel, sizeof rel, "%.*s", (int)nm.len, nm.rel);
    const char *leaf = strrchr(rel, '/');
    snprintf(file, sizeof file, "/mod-%s", leaf ? leaf + 1 : rel);
    const uint64_t size = hos_zs_content_size(mod);
    if (!size || size > LARGEST || !made_paths(file, out, cap, key, sizeof key)) return 0;
    size_t zn = 0, n = 0;
    uint8_t *z = file_read(mod, &zn), *d = NULL;
    if (!z) return 0;
    const uint64_t hash = fnv(fnv(now.hash, rel, strlen(rel)), z, zn);   /* (its bytes: a mod updated in place has the same path) */
    Font in = {0};
    in.size = (uint32_t)size;
    const uint64_t made = f ? font_size(&in, now.nfont) : size;
    if (made_already(out, key, hash, made)) return free(z), hos_log("prompts: %s: the mod's, as made before", rel), 1;
    d = hos_zs_decode(z, zn, &n, LARGEST);
    free(z);
    int done = 0;
    if (d && n == size) {
        if (m) {
            done = put_letters_mod(m, d, n);
        } else if (font_in(f, d, n, &in)) {
            uint8_t *more = realloc(d, (size_t)made);
            if (more) d = more, done = font_put(&in, d, now.font, now.nfont);
        }
    }
    const int ok = done > 0 && made_write(out, key, hash, d, (size_t)made);
    free(d);
    hos_log("prompts: %s: the mod's: %s", rel, ok ? f ? "its button font replaced" : "the action prompt's letters changed"
            : done > 0 ? "could not be written: served as it is" : f ? "its button font is not the game's: served as it is"
            : "without the game's letters: served as it is");
    return ok;
}

enum { COMMON, MESSAGES, FONT };
/* the file of `kind` (its name in the plan, its unpacked size there and once changed) made into cache/prompts/, its path into out;
   0 when it cannot be: the game's own is served */
static int make(int kind, const void *of, Name nm, uint32_t size, uint32_t size_made, char *out, size_t cap) {
    char rel[256], key[MAX_PATH];
    snprintf(rel, sizeof rel, "%.*s", (int)nm.len, nm.rel);
    if (hos_zs_romfs_content_size(rel) != size) {
        hos_log("prompts: %s is not the one the build read: the game's own", rel);
        return 0;
    }
    if (!made_paths(rel, out, cap, key, sizeof key)) {
        hos_log("prompts: %s: the cache folder's path is too long: the game's own", rel);
        return 0;
    }
    const uint64_t hash = fnv(now.hash, rel, strlen(rel));
    if (made_already(out, key, hash, size_made)) return hos_log("prompts: %s as made before", rel), 1;
    size_t n = 0;
    uint8_t *d = hos_zs_read_romfs(rel, &n, LARGEST);
    int done = 0;
    if (d && n == size && size_made > size) {
        uint8_t *more = realloc(d, size_made);
        if (more) d = more; else n = 0;
    }
    if (d && n == size)
        done = kind == COMMON ? common_put(&now.plan, now.face, now.bind, d, n)
             : kind == FONT ? font_put(of, d, now.font, now.nfont)
             : put_letters(&now.plan, now.face, now.bind, d, n, ((const Messages *)of)->letters, ((const Messages *)of)->nletters);
    const int ok = done > 0 && made_write(out, key, hash, d, size_made);
    free(d);
    hos_log("prompts: %s: %s", rel, ok ? kind == FONT ? "the button font replaced" : "the action prompt's buttons changed"
            : done > 0 ? "could not be written: the game's own" : "nothing of it is as the build read it: the game's own");
    return ok;
}

/* The size table: 0 not looked at, 1 ours is served (or will be), 2 none can be: no font archive then */
static int table_state;
static char table_key[MAX_PATH], table_path[MAX_PATH + 16];   /* (now.made and the table's name, whole) */

static void table_find(void *arg, const char *file, int is_dir, uint64_t size) {   /* (hos_romfs_list's visit) */
    (void)size;
    char *key = arg;   /* (its lower-case name, or "" for the Switch 2's) */
    char low[MAX_PATH];
    if (is_dir || (size_t)snprintf(low, sizeof low, "system/resource/%s", file) >= sizeof low) return;
    for (char *p = low; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    if (key[0] ? strcmp(low, key) != 0 : strncmp(low, TABLE_PATH, sizeof TABLE_PATH - 1) || !strstr(low, ".nin_ounce_nvn2.rsizetable.zs"))
        return;
    snprintf(key, MAX_PATH, "%s", low);
    snprintf(table_path, sizeof table_path, "System/Resource/%s", file);
}

/* the table the game opens (key, lower case; NULL: the font asked first, the Switch 2's), or a mod's in its place (mod), with the
   font archives' entries raised, in cache/prompts/rsizetable.zs. The caller holds files_lock */
static void table_make(const char *key, const char *mod) {
    static int with_mod;   /* (a mod's asked after ours was made: made again with it) */
    if (table_state && (!mod || with_mod)) return;
    with_mod = mod != NULL;
    table_state = 2;
    snprintf(table_key, sizeof table_key, "%s", key ? key : "");
    table_path[0] = 0;
    char rel[sizeof table_path];
    hos_romfs_list("System/Resource", table_find, table_key);
    snprintf(rel, sizeof rel, "%s", table_path);
    size_t n = 0, zn = 0;
    uint8_t *raw = rel[0] ? hos_zs_read_romfs(rel, &n, 64u << 20) : NULL;
    Restbl *game = raw ? restbl_parse(raw, n) : NULL, *t = game;
    free(raw);
    if (game && mod) {
        uint8_t *z = file_read(mod, &zn);
        raw = z ? hos_zs_decode(z, zn, &n, 64u << 20) : NULL;
        t = raw ? restbl_parse(raw, n) : NULL;
        free(z), free(raw);
    }
    int raised = 0;
    for (uint32_t i = 0; game && t && i < now.plan.nfonts; i++) {
        const Font *f = &now.plan.fonts[i];
        char font[256], fkey[256];
        uint32_t entry = 0;
        snprintf(font, sizeof font, "%.*s", (int)f->name.len, f->name.rel);
        restbl_key(font, fkey, sizeof fkey);
        if (!restbl_get(game, fkey, &entry)) continue;
        uint32_t theirs = 0;
        char file[MAX_PATH];
        const uint64_t size = hos_mods_file(font, file, sizeof file) ? hos_zs_content_size(file) : 0;   /* (a mod's, larger) */
        if (size > f->size && size <= LARGEST) entry += ((uint32_t)size - f->size + 0xff + 31) & ~31u;   /* (font_size's padding) */
        const uint32_t need = hos_totk_prompts_entry(font, entry);
        raised += restbl_get(t, fkey, &theirs) && theirs >= need ? 1 : restbl_raise(t, fkey, need);
    }
    n = 0;
    uint8_t *w = raised == (int)now.plan.nfonts && raised ? restbl_write(t, &n) : NULL;
    snprintf(table_path, sizeof table_path, "%srsizetable.zs", now.made);
    if (w && hos_zs_write(table_path, w, n)) table_state = 1;
    hos_log("prompts: %s: %s", rel[0] ? rel : key ? key : "the resource size table",
            table_state == 1 ? "the font archives' entries raised" : "it cannot take the prompts' font: the game's own icons in texts");
    free(w);
    if (t != game) restbl_free(t);
    restbl_free(game);
}

/* The entry a font archive (rel) needs in a size table whose entry for the game's own is `entry`: that and what the archive grows
   with the build's font, whatever the face; `entry` for any other file, or without the prompts */
uint32_t hos_totk_prompts_entry(const char *rel, uint32_t entry) {
    static volatile LONG size;   /* (the build's font's, 0 not read) */
    const Plan *p = env_on_or("HOS_TOTK_PROMPTS", 1) ? plan_read() : NULL;
    char path[MAX_PATH];
    if (!p) return entry;
    if (!size && hos_prompts_asset("External.bfotf", path, sizeof path)) {
        FILE *f = fopen(path, "rb");
        if (f && !fseek(f, 0, SEEK_END)) InterlockedExchange(&size, (LONG)ftell(f));
        if (f) fclose(f);
    }
    for (uint32_t i = 0; size > 0 && i < p->nfonts; i++)
        if (same(p->fonts[i].name, rel)) return entry + ((font_size(&p->fonts[i], (uint32_t)size) - p->fonts[i].size + 31) & ~31u);
    return entry;
}

/* prompts.c's hos_prompts_romfs in this game: the file served for a RomFS path (key: lower case), 1 with one in out. mod: a mod's
   file for it, or NULL: a font or message archive of a mod's gets the prompts too where it can (make_mod) */
int hos_totk_prompts_romfs(const char *key, const char *mod, char *out, size_t cap) {
    static char fonts[FONTS_MAX][MAX_PATH], messages[MESSAGES_MAX][MAX_PATH];
    static char font_state[FONTS_MAX], message_state[MESSAGES_MAX];   /* 0 not made, 1 made, 2 cannot be */
    /* (a mod's: the file last made of, and what came of it: another mod's may take its place while the game runs) */
    static char mod_of[FONTS_MAX + MESSAGES_MAX][MAX_PATH], mod_made[FONTS_MAX + MESSAGES_MAX][MAX_PATH], mod_state[FONTS_MAX + MESSAGES_MAX];
    const size_t n = strlen(key);
    const int table = !strncmp(key, TABLE_PATH, sizeof TABLE_PATH - 1) && n > 14 && !strcmp(key + n - 14, ".rsizetable.zs");
    if (!table && strncmp(key, "font/", 5) && strncmp(key, "mals/", 5)) return 0;
    if (!on()) return 0;
    const char *path = NULL;
    AcquireSRWLockExclusive(&files_lock);
    if (table) {
        table_make(key, mod);
        if (table_state == 1 && !strcmp(key, table_key)) path = table_path;
    }
    for (uint32_t i = 0; !table && !path && i < now.plan.nfonts; i++) {
        const Font *f = &now.plan.fonts[i];
        if (!same(f->name, key)) continue;
        if (!table_state) table_make(NULL, NULL);
        if (mod) {   /* (its button font, when it is not replaced, has none of the build's icons) */
            if (table_state == 1 && (!mod_state[i] || strcmp(mod_of[i], mod)))
                mod_state[i] = make_mod(f, NULL, mod, mod_made[i], MAX_PATH) ? 1 : 2, snprintf(mod_of[i], MAX_PATH, "%s", mod);
            if (table_state == 1 && mod_state[i] == 1) path = mod_made[i];
            hos_totk_prompts_live_font(path != NULL);
            break;
        }
        if (table_state == 1 && !font_state[i])
            font_state[i] = make(FONT, f, f->name, f->size, font_size(f, now.nfont), fonts[i], MAX_PATH) ? 1 : 2;
        if (font_state[i] == 1) path = fonts[i];
        hos_totk_prompts_live_font(path != NULL);
    }
    for (uint32_t i = 0; !table && !path && i < now.plan.nmessages; i++) {
        const Messages *m = &now.plan.messages[i];
        if (!same(m->name, key)) continue;
        if (mod) {
            const uint32_t k = FONTS_MAX + i;
            if (!mod_state[k] || strcmp(mod_of[k], mod))
                mod_state[k] = make_mod(NULL, m, mod, mod_made[k], MAX_PATH) ? 1 : 2, snprintf(mod_of[k], MAX_PATH, "%s", mod);
            if (mod_state[k] == 1) path = mod_made[k];
            break;
        }
        if (!message_state[i]) message_state[i] = make(MESSAGES, m, m->name, m->size, m->size, messages[i], MAX_PATH) ? 1 : 2;
        if (message_state[i] == 1) path = messages[i];
    }
    if (path) snprintf(out, cap, "%s", path);
    ReleaseSRWLockExclusive(&files_lock);
    return path != NULL;
}

/* totk_layout.c: the Common archive (rel) with the prompts alone, for a picture the game's own layouts fit; 1 with it in out, 0
   the game's own (or a mod's: mod_has) */
int hos_totk_prompts_common(const char *rel, char *out, size_t cap) {
    static char path[MAX_PATH];
    static int state;
    char mod[MAX_PATH];
    if (!on() || !same(now.plan.common, rel) || hos_mods_file(rel, mod, sizeof mod)) return 0;
    AcquireSRWLockExclusive(&files_lock);
    if (!state)
        state = make(COMMON, NULL, now.plan.common, now.plan.common_size, now.plan.common_size, path, sizeof path) ? 1 : 2;
    ReleaseSRWLockExclusive(&files_lock);
    if (state == 1) snprintf(out, cap, "%s", path);
    return state == 1;
}

/* totk_layout.c, as it makes that archive for another picture shape: the prompts put into its bytes (their size stays) */
void hos_totk_prompts_common_put(const char *rel, uint8_t *d, size_t n) {
    if (!on() || !same(now.plan.common, rel)) return;
    const int done = common_put(&now.plan, now.face, now.bind, d, n);
    hos_log("prompts: %s: %s", rel, done > 0 ? "the action prompt's buttons changed" : "nothing of it is as the build read it");
}

/* ---- what totk_prompts_live.c asks */
int hos_totk_prompts_live_plan(HosTotkPromptsPlan *o) {
    if (!on() || !now.live) return 0;
    const Plan *p = &now.plan;
    *o = (HosTotkPromptsPlan){p->common_size, p->layout_at, p->layout_len, p->npanes, p->panes, p->ntargets, p->picture, p->targets};
    return 1;
}
void hos_totk_prompts_sides(int face, const int *bind, int side[4]) { diamond_sides(face, bind, side); }
const uint8_t *hos_totk_prompts_picture(uint32_t i, int face, const int *bind) {
    const Plan *p = &now.plan;
    const uint32_t pic = face < 0 ? NONE : picture_of(p, face, bind, rd32le(p->targets + 16 * (size_t)i + 4));
    return p->pictures + (size_t)(pic < p->npictures ? pic : rd32le(p->own + 4 * (size_t)i)) * p->picture;
}
int hos_totk_prompts_codes(int face, const int *bind, uint16_t code[GAME_PROMPTS_SHOWN_N], uint16_t letter[4]) {
    for (int b = 0; b < 4; b++) {
        const uint32_t c = shown(face, bind, b, now.plan.letters, now.plan.key_letters);
        letter[b] = (uint16_t)(c == NONE ? (uint32_t)"ABXY"[b] : c);
    }
    return now.otf && game_prompts_font_shown(now.otf, now.notf, face, bind, code);
}
