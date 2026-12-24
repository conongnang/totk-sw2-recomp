/* The text entry window for nn::swkbd::ShowKeyboard (host/swkbd_window.c, host/nn_swkbd.c) */
#ifndef LONGSHOT_SWKBD_WINDOW_H
#define LONGSHOT_SWKBD_WINDOW_H
#include "swkbd_answer.h"

/* Asks the player for a text: *a's limits, and its text as the start. Returns when the player is done, 1 with the text
   or the cancel in *a; 0 at once with *a untouched where there is no window to ask in (the caller answers itself).
   A guest thread's: its virtual core is given up meanwhile */
int hos_swkbd_window(SwkbdAnswer *a);
/* 1 while the window is up, and until what closed it is let go: the game gets no input (host/game_settings.h) */
int hos_swkbd_open(void);
/* The player asked to quit (host/rx_backend.c rx_close_asked): an open window is cancelled, none opens again */
void hos_swkbd_close_asked(void);
/* HOS_SWKBD_SHOW=<seconds>: a frame's start on the game's main thread (host/nn_vi.c) */
void hos_swkbd_show_point(void);
#endif
