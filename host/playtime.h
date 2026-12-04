/* (longshot) Play time in the profile, across runs (host/playtime.c). */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* Starts the counter (hos_main.c, once the window is made): reads <profile>/saves/modstore/playtime.txt, then counts the
   seconds the game presents frames with its window in front. Nothing without a profile. */
void hos_playtime_start(void);
/* The seconds played in this profile, this run's included; 0 when not counted */
uint64_t hos_playtime_seconds(void);

/* playtime.txt's text: "total_seconds <n>", a line end after it or none, a UTF-8 byte order mark before it or none.
   1 when b[0..n) reads so with n at most a hundred years (its seconds in *seconds), else 0 */
int hos_playtime_parse(const char *b, size_t n, uint64_t *seconds);
/* The text of a total, into out; its length */
int hos_playtime_format(uint64_t seconds, char *out, size_t cap);
