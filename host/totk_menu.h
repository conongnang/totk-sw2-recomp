/* (totk) The mouse in TotK's own menus: host/totk_menu.c, called by host/nn_hid.c's read of the player's pad */
#ifndef HOS_TOTK_MENU_H
#define HOS_TOTK_MENU_H
#include <stdint.h>
/* what has the mouse: the game's play; a menu with the focus box, the pointer free; the map, whose cursor the captured
   mouse moves; a dialogue box (the row "Mouse clicks in dialogue") */
enum { HOS_TOTK_MENU_NONE, HOS_TOTK_MENU_POINTER, HOS_TOTK_MENU_MAP, HOS_TOTK_MENU_TALK };
int hos_totk_menu_read(int used, int kbm, int script, uint64_t *taps, int32_t stick[4]);
void hos_totk_menu_clicks(int state, int counts[2], uint64_t *taps);
void hos_totk_menu_keys(int *key);
int hos_totk_menu_open(void);   /* 1 while a menu, the map, a strip, the Purah Pad's camera or a dialogue box is open, and from the title screen
                                  (or the start) until a load has brought play's own display up */
int hos_totk_quickload_running(void);                                  /* (totk_quicksave.c) */
/* (nn_hid.c) the input script's pointer: 1 with a place (PX=, PY=, the picture as 1920x1080), the buttons held
   (HOS_MOUSE_*) and the wheel's notches since the last call */
int hos_script_pointer(float at[2], uint32_t *held, int *wheel);
/* (display.c) */
void hos_mouse_game_menu(void);
void hos_mouse_game_menu_gone(void);
int hos_mouse_game_pointer(int *x, int *y, int *w, int *h, uint32_t *pressed, int *wheel);
int hos_mouse_wheel_take(void);
#endif
