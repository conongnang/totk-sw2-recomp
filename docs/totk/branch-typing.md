# Branch fix/typing: naming a horse

**The gap.** `nn::swkbd::ShowKeyboard` answered at once with `HOS_SWKBD_ANSWER`, the game's initial text or "Horse", so a
player could not name a horse. TotK calls it in one place (main `6fc84352`: `0x8225c4f8`, reached from `0x8261b114` in the
body of the AI node `OneShotInputHorseName`), with at most 9 characters and `@` `%` `\` disabled. The node waits in the call
and goes on after it; a cancel or an empty text takes its "not named" way.

**The change.** The call opens a text entry window of the host's over the game's (`host/swkbd_window.c`, its state in
`host/swkbd_field.h`) and waits for it. Keyboard: type, Backspace, Ctrl+V, Enter, Esc. Mouse: click the keys. Controller: D-pad
or left stick, A types, B deletes (as bound), L Shift, Plus OK. The text starts empty, or with the game's initial text.

Why a window, not the Insert menu's text field: the call blocks a job in the middle of a frame, and the menu and the mods'
screens need the game's presents and its main thread. That the frame stops there is read from the code, not seen in a run.
Fullscreen is a borderless window, so an owned window lies over it; Exclusive fullscreen is left while it is open.

- **Renderer, audio, messages:** the window has its own thread; the guest thread gives up its virtual core and waits.
- **Quit while open:** `rx_close_asked` cancels it before the renderer's close waits for frames. Alt+F4 in the window only cancels it.
- **Pause in background:** the window is the game's process, so the game counts as in front. With the player in another
  program the text waits, with the game's thread already waiting in the call; the sound goes on, or is silent there where
  Pause in background or Mute in background is on.
- **The game's input** is held while it is open and until what closed it is let go (at most 1.5 s).
- **No window** in a run with `HOS_HEADLESS`, `HOS_INPUT_PLAY` or `HOS_WINDOW_NOACTIVATE`, without a visible game window, or
  not on Windows: the old answer. Linux has no window yet.
- **Switches:** `HOS_SWKBD_ANSWER` answers with no window, as before; `HOS_SWKBD_WINDOW=0` gives the old behaviour;
  `HOS_SWKBD_SHOW=<seconds>` opens it once in any scene, its answer only logged (also with `HOS_WINDOW_NOACTIVATE`).

The UTF-16 rules are TotK Recomp's 62b4b1b1: half a surrogate pair is dropped, a number pad takes no pair.

**How checked.** `tests/test_swkbd_answer.py` (two of its new cases fail before the UTF-16 change). `tests/test_swkbd_field.py`: the
field, and on Windows the real window over a stand-in owner off the screen: typing, a controller alone, cancel, a quit with
the owner's thread stuck, the switches. `--picture file.bmp` writes the window as drawn.

**Not proven without a run:** the window over the real game (focus, cursor, fullscreen), a controller through SDL there, the
stable itself, and the frame after a long wait. The controller's grid has Latin letters, digits and `' - . !` only. The host
turns Windows' input methods off for the whole process (`host/display.c`), so Japanese, Chinese or Korean text can only be
pasted. A scripted run's presses do not reach the window.

## Handed to menumouse

The mouse in the ability wheel and the D-pad strips. No place in the Switch 2 main was found: this branch only read code.
While L is held `mouse_stick(..., pointing)` in `host/nn_hid.c` already makes the mouse a held pointing stick, and
`hos_totk_mouse_native(wheel)` hands it over in Native; the D-pad strips have no such handling. TotK Recomp's
`mouse_shortcut` and `menu_cursor_shortcut_kind` go by the screens `ShortCutMainItem_00` (the wheel) and `ShortCut_00` (the
strips).
