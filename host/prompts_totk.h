/* (totk) Tears of the Kingdom's button prompts (host/prompts_totk.c), and what they ask of host/prompts.c. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "romfs.h"   /* (hos_romfs_list, HosRomfsVisit) */

/* ---- prompts_totk.c (each asked in this game alone: hos_game_is_totk) */
/* hos_prompts_romfs's answer: the file served for a RomFS path (key: lower case), 1 with it in out */
int hos_totk_prompts_romfs(const char *key, const char *mod, char *out, size_t cap);
/* the size table's entry a RomFS file needs with the prompts' font in it, `entry` when they do not grow it */
uint32_t hos_totk_prompts_entry(const char *rel, uint32_t entry);
/* the Common layout archive for totk_layout.c: a file of it with the prompts, or the prompts put into its bytes */
int hos_totk_prompts_common(const char *rel, char *out, size_t cap);
void hos_totk_prompts_common_put(const char *rel, uint8_t *d, size_t n);

/* ---- prompts.c */
/* the path of a file the build made in the game folder's prompts/; 0 when it is not there */
int hos_prompts_asset(const char *file, char *out, size_t cap);
/* the face this start shows (found once), the controls laid out for the controller (waited for up to 1.5 s), and cache/prompts/, made, with its separator;
   0 without either */
int hos_prompts_start(int *face, char *made, size_t cap);
/* the build's font bound to a face and controls, decrypted behind its 8-byte header (malloc, *n bytes, *key the XOR key,
   *bound the buttons bound); NULL none */
uint8_t *hos_prompts_font_bound(int face, const int *bind, long *n, uint32_t *key, int *bound);
