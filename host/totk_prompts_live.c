/* (totk) Tears of the Kingdom's button prompts while the game runs: a new face (the Button prompts row, or its Auto with the
   device last used) or new controls shown at once, where host/prompts_totk.c's files made them only at the next start.
   prompts.c hos_prompts_live gives the face and the controls ten times a second (hos_totk_prompts_live_set); on a change:

   - texts. The font served holds every face's icons and every key's, each at a code of its own. The game asks the SDK's
     nn::fontll::ScalableFontEngine for a glyph by its code: the three functions it asks (whether a font has it, its advance,
     its picture) get the code of the icon shown now in place of the game's (U+E040 on), and the diamond's letters, codes of their
     own in the files served (HOS_TOTK_LETTER_CODE), the letter shown now. The game keeps the glyphs drawn in a tree by code, size
     and font. The two functions every look and every entry go through (the sites totk.glyphFind and totk.glyphAdd) get the
     shown icon's code too, so each icon has an entry of its own, and all else that is drawn stays. A change then only counts the
     font manager's glyphs one on (the site totk.fontFrame), as the game does when new ones were drawn: every text box asks
     for its glyphs again. Twice, 150 ms apart: a box that was being drawn as the first came may have taken an old one.
     (Not the manager's reset, its byte +0x3e: that drops every glyph, and all text was gone for two frames each time a menu
     with the mouse's buttons opened or closed.)
   - the action prompt's images. The Common layout archive is used where it was unpacked, so its place is known as its
     DoCommand_00 layout is built (the site totk.layoutBuild has the BFLYT's address), and the images are written there, each
     only over bytes that are the game's or this file's own, and marked for the renderer.
   - the diamond. Each DoCommand_00 on screen has its panes moved right before it is calculated (the site totk.layoutCalc):
     a value (a place, a turn, a scale, an origin) that is one of the four sides' becomes the one of the button's side now, and
     anything else, a value an animation has set, stays. The layout in the archive keeps the start's sides, so one built later is
     moved like the others.

   The method is TotK Recomp's (github.com/valentderah/totk-pc-recomp 12eac022; MIT, Copyright (c) 2026 Valiantsin
   Dzerakh; there after IamSwan's and dx09271's pull requests and Weeping of the Empire, MIT): the codes changed at the font
   engine, the glyphs asked again twice (theirs by the glyph cache's reset flag), the panes of nn::ui2d and their offsets.
   The places in the Switch 2 Edition's main were found by their code (docs/totk/branch-icons.md).

   HOS_TOTK_PROMPTS_LIVE=0 (read by prompts_totk.c): the prompts chosen at the start stay until the next one.

   tests/test_totk_prompts.py compiles this file beside prompts_totk.c, over a made-up font manager, archive and layout. */
#ifndef TOTK_PROMPTS_TEST
#include "hos.h"
#endif
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "prompts_parts.h"
#include "prompts_totk.h"

int64_t hos_now_ns(void);

#define AGAIN_NS 150000000ll   /* from the first time the texts ask for their glyphs again to the second */
#define BUILT_MAX 8            /* the DoCommand_00 layouts known at once (the game keeps one or two) */
#define PANES_MAX 1000         /* a walk of a layout's panes stops there: not a tree this knows */

static volatile LONG shown_codes[GAME_PROMPTS_SHOWN_N], shown_letters[4];   /* (0: the code itself) */
static volatile LONG font_ours;     /* 1: the font served has the icons; 2 one is not ours: the codes stay */
static volatile LONG generation;    /* counts the changes, from the start's on */
static volatile LONG live_on;       /* a face was set: the files served are the live part's */
static volatile LONG codes_asked, asked;   /* (said once each: that the game's code reaches these) */

static SRWLOCK lock = SRWLOCK_INIT;   /* what follows */
static int shown_face = -1, shown_bind[BINDS], side_now[4], side_start[4];
static int face_start, bind_start[BINDS], face_put, bind_put[BINDS];   /* (the archive as served has the start's images, and then those put) */
static uint64_t archive;              /* the Common archive in guest memory, 0 not seen */
static HosTotkPromptsPlan plan;
static int have_plan;
typedef struct { uint64_t layout; LONG generation; int side[4]; } Built;
static Built built[BUILT_MAX];
static volatile LONG nbuilt;          /* (the entries in use at most: the calculated layouts' quick look) */

/* ---- guest memory: read only where the runtime has it mapped */
static const uint8_t *guest(uint64_t a, uint64_t n) { return a && hos_mem_region(a, n) ? GP(a) : NULL; }
static int load(uint64_t a, void *v, size_t n) {
    const uint8_t *p = guest(a, n);
    if (p) memcpy(v, p, n);
    return p != NULL;
}
static int load64(uint64_t a, uint64_t *v) { return load(a, v, 8); }

/* ---- texts */

/* the code to ask the font for in place of the game's */
static uint32_t code_shown(uint32_t code) {
    if (code >= HOS_TOTK_LETTER_CODE && code < HOS_TOTK_LETTER_CODE + 4) {
        const LONG c = shown_letters[code - HOS_TOTK_LETTER_CODE];
        return c ? (uint32_t)c : code;
    }
    if (code < GAME_PROMPTS_SHOWN_AT || code >= GAME_PROMPTS_SHOWN_AT + GAME_PROMPTS_SHOWN_N || font_ours != 1) return code;
    const LONG c = shown_codes[code - GAME_PROMPTS_SHOWN_AT];
    return c ? (uint32_t)c : code;
}
static int code_hook(Ctx *c, int reg) {
    if (!live_on) return 0;   /* (another game's font engine, or HOS_TOTK_PROMPTS_LIVE=0) */
    const uint32_t was = (uint32_t)c->x[reg], now = code_shown(was);
    if (now != was) {
        c->x[reg] = now;
        if (!codes_asked && !InterlockedExchange(&codes_asked, 1))
            hos_log("prompts: the game asks its fonts for %#x: it gets %#x", was, now);
    }
    return 0;   /* (the SDK's function goes on, with that code) */
}
/* bool CheckGlyphExist(unsigned code); void GetAdvance(short *, short *, int *, int *, unsigned code, unsigned short size);
   AcquireGlyphmap(unsigned code, unsigned short size) */
ENTRY_HOOK_SYM(_ZN2nn6fontll18ScalableFontEngine15CheckGlyphExistEj) { return code_hook(c, 1); }
ENTRY_HOOK_SYM(_ZN2nn6fontll18ScalableFontEngine10GetAdvanceEPsS2_PiS3_jt) { return code_hook(c, 5); }
ENTRY_HOOK_SYM(_ZN2nn6fontll18ScalableFontEngine15AcquireGlyphmapEjt) { return code_hook(c, 1); }

/* (the sites totk.glyphFind and totk.glyphAdd, the entries of f_8112ace0 and f_8112ad2c: a glyph looked for in the tree of those
   drawn, and one put there to be drawn) w1 the code, part of the key: the shown icon's */
int hos_site_totk_glyph(Ctx *c) { return code_hook(c, 1); }

/* (the site totk.fontFrame, f_805a35d4's entry: the screens' work on the font manager, once a frame) x0 the screen manager, its
   +0x418 the owner of the font manager at +0x38, whose u32 +0x38 counts the times new glyphs came: a text box that sees another
   count than its own asks for its glyphs again. The function counts it itself, on this thread */
int hos_site_totk_font_frame(Ctx *c) {
    static LONG seen;   /* (this site's alone: the generation the texts were drawn for; the start's needs nothing) */
    static int64_t again;
    if (!live_on) return 0;
    const LONG g = generation;
    int due = 0;
    if (g != seen) {
        due = seen != 0;
        seen = g;
        if (due) again = hos_now_ns() + AGAIN_NS;
    } else if (again && hos_now_ns() >= again) due = 1, again = 0;
    if (!due) return 0;
    uint64_t owner = 0, manager = 0;
    if (!load64(c->x[0] + 0x418, &owner) || !load64(owner + 0x38, &manager) || !guest(manager, 0x40)) return 0;
    ++*(volatile uint32_t *)GP(manager + 0x38);
    if (InterlockedIncrement(&asked) == 1)
        hos_log("prompts: the game's texts ask for their glyphs again (its font manager %#llx)", (unsigned long long)manager);
    return 0;
}

/* ---- the images and the diamond (the caller holds lock) */

/* the images of the face and controls now, in the archive where the game has it: each over the picture put there last, the
   start's (as served) or the game's own; one that holds anything else is not touched */
static void images_put(void) {
    if (!archive) return;
    const uint8_t *a = guest(archive, plan.common_size);
    if (!a || memcmp(a, "SARC", 4) || rd32le(a + 8) != plan.common_size) {
        hos_log("prompts: the action prompt's archive is no longer at %#llx", (unsigned long long)archive);
        archive = 0;
        return;
    }
    int put = 0, others = 0;
    for (uint32_t i = 0; i < plan.ntargets; i++) {
        uint8_t *d = (uint8_t *)GP(archive + rd32le(plan.targets + 16 * (size_t)i));
        const uint8_t *want = hos_totk_prompts_picture(i, shown_face, shown_bind);
        if (!memcmp(d, want, plan.picture)) continue;
        if (memcmp(d, hos_totk_prompts_picture(i, face_put, bind_put), plan.picture) &&
            memcmp(d, hos_totk_prompts_picture(i, face_start, bind_start), plan.picture) &&
            memcmp(d, hos_totk_prompts_picture(i, -1, shown_bind), plan.picture)) {
            others++;
            continue;
        }
        memcpy(d, want, plan.picture);
        HOS_WRITTEN(d, plan.picture);
        put++;
    }
    face_put = shown_face;
    memcpy(bind_put, shown_bind, sizeof bind_put);
    if (put || others)
        hos_log("prompts: %d of the action prompt's images written where the game has them%s", put,
                others ? "; the others hold something else" : "");
}

static const uint8_t *pane_of(uint32_t i) { return plan.panes + (size_t)i * HOS_TOTK_FOLLOW_SIZE; }
static const uint8_t *side_of(const uint8_t *f, int side) { return f + HOS_TOTK_FOLLOW_SIDES + side * HOS_TOTK_FOLLOW_SIDE; }

/* whether the BFLYT at b (plan.layout_len bytes) is the DoCommand_00 the build read, with its panes on these sides */
static int layout_on(const uint8_t *b, const int side[4]) {
    for (uint32_t i = 0; i < plan.npanes; i++) {
        const uint8_t *f = pane_of(i), *p = b + (rd32le(f + HOS_TOTK_FOLLOW_AT) - plan.layout_at);
        const uint8_t *v = side_of(f, side[f[HOS_TOTK_FOLLOW_BUTTON]]);
        if (memcmp(p + 12, f, 24) || memcmp(p + 0x2c, v, 32) || p[9] != v[32]) return 0;
    }
    return 1;
}

/* (the site totk.layoutBuild, f_8037a2a4's entry: a layout about to be built) x0 the layout, x3 its BFLYT, where the game has it */
int hos_site_totk_layout_build(Ctx *c) {
    if (!live_on) return 0;
    const uint64_t layout = c->x[0], bflyt = c->x[3];
    const uint8_t *b = guest(bflyt, 0x14);
    AcquireSRWLockExclusive(&lock);
    if (!have_plan) have_plan = hos_totk_prompts_live_plan(&plan) ? 1 : 2;
    int at = -1;
    for (int i = 0; i < nbuilt; i++)   /* (another layout built where one of these was: that one is gone) */
        if (built[i].layout == layout) built[i].layout = 0;
    static const int own[4] = {0, 1, 2, 3};
    const int *side = NULL;
    if (have_plan == 1 && plan.npanes && b && !memcmp(b, "FLYT", 4) && rd32le(b + 12) == plan.layout_len &&
        (b = guest(bflyt, plan.layout_len)) != NULL)
        side = layout_on(b, side_start) ? side_start : layout_on(b, own) ? own : NULL;
    if (side) {
        for (int i = 0; i < BUILT_MAX && at < 0; i++)
            if (!built[i].layout) at = i;
        static int next;   /* (more than are followed at once: the oldest goes) */
        if (at < 0) at = next++ % BUILT_MAX;
        memcpy(built[at].side, side, sizeof built[at].side);
        built[at].generation = 0;
        __atomic_store_n(&built[at].layout, layout, __ATOMIC_RELEASE);
        if (nbuilt <= at) __atomic_store_n(&nbuilt, at + 1, __ATOMIC_RELEASE);
        /* (the archive the layout is in: used where it was unpacked, so its images are at their places in it) */
        const uint64_t a = bflyt - plan.layout_at;
        const uint8_t *s = guest(a, plan.common_size);
        const int whole = s && !memcmp(s, "SARC", 4) && rd32le(s + 8) == plan.common_size;
        if (whole && archive != a) {
            archive = a;
            hos_log("prompts: the action prompt's layout %#llx, its archive at %#llx", (unsigned long long)layout, (unsigned long long)a);
        }
        if (whole) images_put();
        else {
            static int said;
            if (!said++) hos_log("prompts: the action prompt's layout %#llx is not in its archive: its images follow at the next start",
                                 (unsigned long long)layout);
        }
    }
    ReleaseSRWLockExclusive(&lock);
    return 0;
}

/* nn::ui2d's Pane, TextBox, Picture and Material here (as on Switch 1 but for the material's textures) */
enum { LAYOUT_ROOT = 0x18, PANE_CHILDREN = 0x20, PANE_NEXT = 0x8, PANE_FLOATS = 0x30, PANE_FLAGS = 0x58, PANE_ORIGIN = 0x5b,
       PANE_TEXT = 0x5c, PANE_NAME = 0xb0, PANE_SIZE = 0xd0, PICTURE_MATERIAL = 0xd8, TEXT_FLAGS = 0x114, TEXT_PLACE = 0x116,
       MATERIAL_COUNTS = 0x10, MATERIAL_TEXTURES = 0x18 };
enum { PANE_DIRTY = 0x10, TEXT_CHANGED = 0x4, TEXT_LAID_OUT = 0x10 };

/* the panes of a layout by the plan's numbers (0 not there); how many were found. No pane is read that is not mapped, and a
   list that does not end stops the walk */
static uint32_t panes_find(uint64_t layout, uint64_t *found) {
    static uint64_t todo[PANES_MAX];   /* (under lock) */
    uint32_t n = 0, left = 0, seen = 0;
    memset(found, 0, plan.npanes * sizeof *found);
    uint64_t root = 0;
    if (!load64(layout + LAYOUT_ROOT, &root)) return 0;
    todo[left++] = root;
    while (left) {
        const uint64_t pane = todo[--left];
        const uint8_t *p = guest(pane, PANE_SIZE);
        if (!p) return 0;
        for (uint32_t i = 0; i < plan.npanes; i++)
            if (!strncmp((const char *)p + PANE_NAME, (const char *)pane_of(i), 24)) {
                n += !found[i];
                found[i] = pane;
                break;
            }
        const uint64_t head = pane + PANE_CHILDREN;
        uint64_t link = 0;
        if (!load64(head + 8, &link)) return 0;
        for (; link != head; seen++) {   /* (a node is the child's own +8: the one before it, the next) */
            if (seen >= PANES_MAX || left >= PANES_MAX) return 0;
            todo[left++] = link - PANE_NEXT;
            if (!load64(link + 8, &link)) return 0;
        }
    }
    return n;
}

/* where the first texture of a base image is: its picture's material's first entry (a u16 of what it is, a pointer at +8); 0
   when it is not a plain one */
static uint64_t texture_at(uint64_t pane) {
    uint64_t material = 0, textures = 0;
    uint32_t counts = 0;
    uint16_t kind = 0;
    if (!load64(pane + PICTURE_MATERIAL, &material) || !load(material + MATERIAL_COUNTS, &counts, 4) || !(counts & 3) ||
        !load64(material + MATERIAL_TEXTURES, &textures) || !load(textures, &kind, 2) || kind & 0x1100 || !guest(textures, 16)) return 0;
    return textures + 8;
}

/* one pane from the sides its layout has to those of now: each value that is a side's becomes the new side's; how many did */
static int pane_put(const uint8_t *f, uint64_t pane, int side) {
    uint8_t *const p = GP(pane);
    const uint8_t *want = side_of(f, side);
    int done = 0;
    for (int i = 0; i < 9; i++) {   /* (eight floats and the origin) */
        const size_t o = i < 8 ? 4u * (size_t)i : 32, n = i < 8 ? 4 : 1;
        uint8_t *const d = p + (i < 8 ? PANE_FLOATS + 4 * i : PANE_ORIGIN);
        if (!memcmp(d, want + o, n)) continue;
        for (int s = 0; s < 4; s++)
            if (!memcmp(d, side_of(f, s) + o, n)) {
                memcpy(d, want + o, n);
                done++;
                break;
            }
    }
    if (done) p[PANE_FLAGS] |= PANE_DIRTY;
    if (f[HOS_TOTK_FOLLOW_KIND] == HOS_TOTK_PANE_TEXT && guest(pane, TEXT_PLACE + 2) && p[TEXT_PLACE] != want[33])
        for (int s = 0; s < 4; s++)
            if (p[TEXT_PLACE] == side_of(f, s)[33]) {
                p[TEXT_PLACE] = want[33];
                p[TEXT_FLAGS] |= TEXT_CHANGED;   /* (laid out again, as the game's own SetString has it) */
                p[PANE_TEXT] &= (uint8_t)~TEXT_LAID_OUT;
                done++;
                break;
            }
    return done;
}

/* whether a layout may be without the pane f names: an action's text, which the layout has twice, for Traditional Chinese
   (T_GuideA_TW) and for the other languages (T_GuideA_00). The game builds the layout without the ones of the language it is
   not in: 59 of the 64 panes in English */
static int pane_optional(const uint8_t *f) { return !strncmp((const char *)f, "T_Guide", 7); }

static void panes_put(Built *b) {
    static uint64_t found[PANES_MAX];   /* (under lock) */
    static int said;
    if (!memcmp(b->side, side_now, sizeof b->side)) return;
    const uint32_t n = plan.npanes <= PANES_MAX ? panes_find(b->layout, found) : 0;
    const uint8_t *missing = NULL;
    for (uint32_t i = 0; n && i < plan.npanes && !missing; i++)
        if (!found[i] && !pane_optional(pane_of(i))) missing = pane_of(i);
    if (!n || missing) {
        if (!said++) hos_log("prompts: the action prompt's layout %#llx has %u of its %u panes (not %.24s): its buttons stay on their "
                             "sides", (unsigned long long)b->layout, n, plan.npanes, missing ? (const char *)missing : "any");
        return;
    }
    uint64_t texture[4] = {0};   /* (each side's, from the base image of the button there: X's, say, at the top) */
    int done = 0;
    for (uint32_t i = 0; i < plan.npanes; i++) {
        const uint8_t *f = pane_of(i);
        if (!found[i]) continue;
        const uint64_t t = f[HOS_TOTK_FOLLOW_KIND] == HOS_TOTK_PANE_BASE ? texture_at(found[i]) : 0;
        if (t) load64(t, &texture[b->side[f[HOS_TOTK_FOLLOW_BUTTON]]]);
    }
    for (uint32_t i = 0; i < plan.npanes; i++) {
        const uint8_t *f = pane_of(i);
        if (!found[i]) continue;
        const int side = side_now[f[HOS_TOTK_FOLLOW_BUTTON]];
        done += pane_put(f, found[i], side);
        const uint64_t t = f[HOS_TOTK_FOLLOW_KIND] == HOS_TOTK_PANE_BASE && texture[side] ? texture_at(found[i]) : 0;
        if (t) hos_guest_copy(t, &texture[side], 8);
    }
    memcpy(b->side, side_now, sizeof b->side);
    hos_log("prompts: the action prompt's layout %#llx: A B X Y on sides %d %d %d %d (0 right, 1 bottom, 2 top, 3 left), %d values",
            (unsigned long long)b->layout, side_now[0], side_now[1], side_now[2], side_now[3], done);
}

/* (the site totk.layoutCalc, f_8039bbc8's entry: right before a layout's panes are calculated) x2 the layout. Every layout on
   screen each frame: a look at the few known, and at a change's count */
int hos_site_totk_layout_calc(Ctx *c) {
    const int n = __atomic_load_n(&nbuilt, __ATOMIC_ACQUIRE);
    for (int i = 0; i < n; i++) {
        if (__atomic_load_n(&built[i].layout, __ATOMIC_ACQUIRE) != c->x[2]) continue;
        if (__atomic_load_n(&built[i].generation, __ATOMIC_RELAXED) == generation) return 0;
        AcquireSRWLockExclusive(&lock);
        if (built[i].layout == c->x[2]) {
            __atomic_store_n(&built[i].generation, generation, __ATOMIC_RELAXED);
            panes_put(&built[i]);
        }
        ReleaseSRWLockExclusive(&lock);
        return 0;
    }
    return 0;
}

/* ---- what the host says */

/* (the first call is prompts_totk.c's, as the start's face is chosen and before a file is served: it asks nothing of it that
   waits for the start) */
void hos_totk_prompts_live_set(int face, const int *bind) {
    AcquireSRWLockExclusive(&lock);
    const int first = shown_face < 0;
    if (first || face != shown_face || memcmp(bind, shown_bind, sizeof shown_bind)) {
        uint16_t code[GAME_PROMPTS_SHOWN_N] = {0}, letter[4] = {0};
        hos_totk_prompts_codes(face, bind, code, letter);
        shown_face = face;
        memcpy(shown_bind, bind, sizeof shown_bind);
        hos_totk_prompts_sides(face, bind, side_now);
        if (first) {
            face_start = face_put = face;
            memcpy(bind_start, bind, sizeof bind_start);
            memcpy(bind_put, bind, sizeof bind_put);
            memcpy(side_start, side_now, sizeof side_start);
        }
        for (int i = 0; i < GAME_PROMPTS_SHOWN_N; i++) shown_codes[i] = code[i];
        for (int i = 0; i < 4; i++) shown_letters[i] = letter[i];
        images_put();
        InterlockedIncrement(&generation);
        InterlockedExchange(&live_on, 1);
        static int said;   /* (a menu opened with the mouse is a change too: the first few are said) */
        if (!first && said++ < 20) hos_log("prompts: now the %s icons on these controls", hos_prompt_faces[face]);
    }
    ReleaseSRWLockExclusive(&lock);
}
void hos_totk_prompts_live_font(int ours) {
    if (!ours) InterlockedExchange(&font_ours, 2);
    else InterlockedCompareExchange(&font_ours, 1, 0);
}
int hos_totk_prompts_live_ready(void) { return live_on && font_ours == 1; }
