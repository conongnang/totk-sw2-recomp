/* (totk) Tears of the Kingdom's button prompts (host/prompts_totk.c), and what they ask of host/prompts.c. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "romfs.h"   /* (hos_romfs_list, HosRomfsVisit) */
#include "../game/game.h"   /* (GAME_PROMPTS_SHOWN_N) */

/* ---- prompts_totk.c (each asked in this game alone: hos_game_is_totk) */
/* hos_prompts_romfs's answer: the file served for a RomFS path (key: lower case), 1 with it in out */
int hos_totk_prompts_romfs(const char *key, const char *mod, char *out, size_t cap);
/* the size table's entry a RomFS file needs with the prompts' font in it, `entry` when they do not grow it */
uint32_t hos_totk_prompts_entry(const char *rel, uint32_t entry);
/* the Common layout archive for totk_layout.c: a file of it with the prompts, or the prompts put into its bytes */
int hos_totk_prompts_common(const char *rel, char *out, size_t cap);
void hos_totk_prompts_common_put(const char *rel, uint8_t *d, size_t n);

/* what the live part (totk_prompts_live.c) works from; 0 without it, or with the game's own icons. A pane of the diamond
   (panes, HOS_TOTK_FOLLOW_SIZE bytes each; builder/crates/build-assets/src/prompts/totk.rs Follow): 24 bytes of name, its section's
   place in the archive, its button, its kind (HOS_TOTK_PANE_*), then for each side of the diamond (HOS_TOTK_FOLLOW_SIDE bytes from
   HOS_TOTK_FOLLOW_SIDES) its eight floats from its translation on, its origin and its text's place */
#define HOS_TOTK_FOLLOW_SIZE 176
#define HOS_TOTK_FOLLOW_AT 24
#define HOS_TOTK_FOLLOW_BUTTON 28
#define HOS_TOTK_FOLLOW_KIND 29
#define HOS_TOTK_FOLLOW_SIDES 32
#define HOS_TOTK_FOLLOW_SIDE 36
enum { HOS_TOTK_PANE_PLAIN, HOS_TOTK_PANE_TEXT, HOS_TOTK_PANE_BASE };
typedef struct {
    uint32_t common_size, layout_at, layout_len, npanes;
    const uint8_t *panes;
    uint32_t ntargets, picture;   /* (the images: how many, each one's bytes) */
    const uint8_t *targets;       /* (16 bytes each, its place in the archive first) */
} HosTotkPromptsPlan;
int hos_totk_prompts_live_plan(HosTotkPromptsPlan *o);
void hos_totk_prompts_sides(int face, const int *bind, int side[4]);
/* image i's bytes for a face and controls; face -1: the game's own */
const uint8_t *hos_totk_prompts_picture(uint32_t i, int face, const int *bind);
/* the code to look up for each of the game's button icons (game.h game_prompts_font_shown) and the letter of A, B, X and Y;
   0 when the font has no icons (the letters are set) */
int hos_totk_prompts_codes(int face, const int *bind, uint16_t code[GAME_PROMPTS_SHOWN_N], uint16_t letter[4]);

/* ---- totk_prompts_live.c */
/* the code the files served with the live part have for A's letter in the diamond, B's, X's and Y's after it: letters of no
   language the game has (Latin Extended-D), so that no text of its own holds one, and ordinary ones to its text code */
#define HOS_TOTK_LETTER_CODE 0xa760u
/* the face and the controls shown from now on (prompts.c hos_prompts_live, on any thread) */
void hos_totk_prompts_live_set(int face, const int *bind);
/* a font archive was served: with the build's icons, or not (a mod's, or one that could not be made) */
void hos_totk_prompts_live_font(int ours);
/* what follows at once now: 1 all of it, 0 nothing (the menu asks for a restart) */
int hos_totk_prompts_live_ready(void);

/* ---- prompts.c */
/* the path of a file the build made in the game folder's prompts/; 0 when it is not there */
int hos_prompts_asset(const char *file, char *out, size_t cap);
/* the face this start shows (found once), the controls laid out for the controller (waited for up to 1.5 s), and cache/prompts/, made, with its separator;
   0 without either */
int hos_prompts_start(int *face, char *made, size_t cap);
/* the build's font bound to a face and controls, decrypted behind its 8-byte header (malloc, *n bytes, *key the XOR key,
   *bound the buttons bound); NULL none */
uint8_t *hos_prompts_font_bound(int face, const int *bind, long *n, uint32_t *key, int *bound);
