/* (totk) What a DualSense's triggers do in TotK: host/totk_triggers.c */
#ifndef HOS_TOTK_TRIGGERS_H
#define HOS_TOTK_TRIGGERS_H
#include <stdint.h>
#include "rumble_renhdrum.h"
enum { TOTK_TRIG_QUIET, TOTK_TRIG_NONE, TOTK_TRIG_BOW, TOTK_TRIG_GUARD };
enum { TOTK_VERBS = 5 };
/* The state for Link's five action verbs (-1 none); found: there is a Link; away: a menu, the map, a dialogue box, or the
   player's controls are not the game's */
int totk_trigger_state(const int verb[TOTK_VERBS], int found, int away);
/* How hard a blow the shield just took, percent (0 none): was and is are the first verb before and now */
int totk_trigger_block(int was, int is);

/* (nn_hid.c, the game's thread, each read of the player's pad) counts: the player's controls are the game's now (the
   window in front, the Insert menu closed); buttons: what the game was given */
void hos_totk_triggers_read(int counts, uint64_t buttons);
/* (pad_sdl.c, the pads' thread, each poll while the row is on) Fills game and answers 1 in TotK; 0 in another game. paused:
   the game is held in the background; strength: the Vibration strength, percent */
int hos_totk_triggers(int64_t now, int paused, int strength, RhGame *game);
/* HOS_TOTK_TRIGGER_LOG=1; and how far the game's own ZL and ZR are down then, 0 or 255, for a run without a controller */
int hos_totk_trigger_log(void);
void hos_totk_trigger_depths(int depth[2]);
#endif
