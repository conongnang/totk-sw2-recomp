# fix/port-pace: fast-forward, short key taps, caps by the display's rate (2026-12-24)

Built and checked without the game; nothing here was run in it.

## Fast-forward (this fork's own fault)

- **Fault**: the trigger and speed rows were offered, but `host/totk_frame.c`, which steps TotK, never read the speed.
- **Now**: while the trigger is held the real-time step is the frame's time times the speed, at most 1/15 s, the longest step the
  game was already given (400 % at 60 fps, 200 % at 30 fps). Works at every cap and with Game speed Per frame. Pacing and frame
  generation are as before. The speed is read at each present, so letting go, the Insert menu opening, or the window losing
  focus gives the next frame its own time (pads go on behind other windows only with Controller in background).
- **Not** while the game holds its rate for a memory's movie (a picture a frame), nor with `HOS_TOTK_REALTIME=0`.
- `HOS_FAST_FORWARD` (a test run's) comes first and is unchanged. `KEY_F2` in an input script now holds the F2 trigger.
- **Check**: `tests/test_totk_frame_step.py` (fails with the speed left out).
- **Not proven**: how physics and scenes take steps of 2 to 4 vsyncs for long; sounds and voices keep their own speed, so a
  spoken scene's voices fall behind. ZL and ZR stay the game's buttons too.

## A key tapped between two reads (after T ea8dfad0, 11b87d04)

- **Fault**: `GetAsyncKeyState` says only what is down now. Upstream fixed it for SDL alone; its Windows path still has it.
- **Now**: `host/key_taps.h`. The window notes each press with its message's time; a press no read saw down is given to the
  reads for two game frames, once. Dropped after 250 ms, and when the Insert menu or a text field has the keyboard. The
  menu's and the mods' own press queues are separate and unchanged; the free camera's movement keys go through the same
  bound keys, its Page Up, Page Down and Ctrl are read held, as before. Mouse buttons are as before.
- **Left out**: held keys restored with the focus. Windows' key state is the keyboard's own, so they come back by themselves.
  Linux (`host/posix`) does not note taps.
- **Check**: `tests/test_key_taps.py` (10 to 240 fps, late messages), `tests/test_input_background.py` case `key-tap` (fails
  without it), `tests/test_keyboard_menu_option.py`.

## Caps paced by the display's rate (after T dbab5db6, 42adf577)

- **Fault**: only caps of 60 over a whole number were locked, within 0.5 %.
- **Now**: any cap within 1 % of the display's rate over a whole number. V-Sync Off keeps the old rule. A cap with no near
  divisor, a display of exactly that rate, menus, movies and loads are as before. Never under TotK's 1/240 s. Upward only
  0.2 % (0.5 % for 60 over a whole number, as before): 239 set on a 240 Hz display to stay under its variable refresh stays 239.
- The rate is Windows' ratio (`host/display.c` `hos_display_exact_mhz`, read with the monitors' names each second): the display
  mode's whole number (164 for 164.9 Hz) would pace a cap of 165 at 164, so a whole number alone is taken as not known.
- **Variable refresh** is not known to the program: with V-Sync Auto or On such a display is locked as any other (144 to
  143.9), under 1 % from the cap. V-Sync Auto that ends in immediate presents is locked too: the host does not know the mode.
- **Left out**: the Steam Deck default. `HOS_REFRESH_LOCK=0` turns the lock off.
- **Check**: `tests/test_pacing_policy.py`, `tests/test_monitor_friendly_names.py`, `tests/test_totk_frame_step.py`.
