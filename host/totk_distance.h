/* (totk) TotK's draw distance: the scenery's radii in the actor table (host/totk_distance.c, fix/view). */
#ifndef HOS_TOTK_DISTANCE_H
#define HOS_TOTK_DISTANCE_H
#include <stddef.h>
#include <stdint.h>

/* The Draw distance row's choice at the start: 0 the game's, and in another game */
int hos_totk_distance_choice(void);
/* What a choice asks: percent of the game's radii, and KiB more for ActorInstanceHeap and Actor */
int hos_totk_distance_pct(int choice);
uint32_t hos_totk_distance_heap_kib(int choice);
/* An actor table's scenery radii at pct percent, in place: the kinds of actor changed, -1 not such a table */
int hos_totk_distance_apply(uint8_t *p, size_t n, int pct);
/* The file to read in place of the RomFS file rel: 1 with *out, 0 the game's own */
int hos_totk_distance_redirect(const char *rel, char *out, size_t cap);
/* (host/totk_heap.c) The game was given a HeapDef with the actor heaps grown */
int hos_totk_heap_actors_grown(void);
#endif
