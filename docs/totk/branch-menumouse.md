# fix/menumouse: the mouse in TotK's own menus

**The gap.** The window side of a mouse pointer in the game's menus was there (`host/display.c`: `menus_mouse`,
`hos_mouse_game_menu`, `hos_mouse_game_pointer`), but only `game_core::menus` used it, and its sites (`menu.update`,
`menu.focus`) have no build of TotK. So in TotK the menus took the keys alone, and the left button pressed Y there. The guide
described Ocarina of Time's.

**The change.** `host/totk_menu.c`, after TotK Recomp's `runtime/menu_cursor.c` (`dec303ba`; its log 8ff29be8, ff49f6b6,
366150cb, d0579731, 61e8fd6b, a10c546a, c0ca89fd, 80200fe9, bd414f5a, fddd62ff), called once a read of the pad from
`read_input` (`host/nn_hid.c`). No game code is called and no site added.

| Where | What the mouse does |
|---|---|
| A screen with the game's focus box: title, save and load lists, inventory, System, Options, shops, answers, dialogs | pointer; the entry under it takes the focus; left A, right B, middle Y, wheel the left stick a push a notch |
| The inventory's tabs (`Pouch_00`) | a click on L or R is that button; one on a tab presses L or R until that tab is open |
| The map (no focus box) | the captured mouse is the left stick (the map's cursor), left A, right B, wheel the right stick (zoom) |
| A dialogue box | nothing, unless **Mouse clicks in dialogue** is on (left B, right A, also 500 ms between two lines) |
| A D-pad strip (`ShortCut_00`), the Purah Pad's camera | the wheel: right stick left/right; D-pad up/down |
| The ability wheel | as before: with L held the mouse points on the right stick |

**Rows and switches.** Controls > Keyboard + Mouse: **Mouse in the game's menus** (`menu_mouse`, `HOS_TOTK_MENU_MOUSE`, On)
and **Mouse clicks in dialogue** (`talk_mouse`, `HOS_TOTK_TALK_MOUSE`, Off, as TotK Recomp has it: with one key a button a
click that also skips lines is a choice). `HOS_TOTK_MENU_LOG=1` is the log, `HOS_TOTK_MENU_PANES=1` a
list of every pane the open screens show, with its name and box: the tabs were found with it.

## What was found in the Switch 2 main (`6fc84352`)

Each by the code's shape against 1.4.3's (words with registers and addresses masked), then read where the code stores or
loads the field. All the offsets are 1.4.3's.

| What | Where | How sure |
|---|---|---|
| `eui::ScreenMgr::sInstance` | `0x83c3a8a0` | certain: createInstance `0x80d07f04` (0x450 bytes, disposer at +0x430) and the constructor `0x80d07f84`, 55 of 55 words |
| ScreenMgr +0x8 count, +0x10 screens, +0x3f8 BoxCursorMgr | initialize `0x80d0863c` | certain: allocated and stored there, with BoxCursorMgr +0x8 back to the ScreenMgr |
| `BoxCursorMgr::moveBoxCursor` | `0x829f555c`, in one vtable only | certain: +0x28 controls, control +0x60, screen +0x150, +0x175 bit 2, 39 of 40 words |
| BoxCursorControl +0x58 (box at), +0x60 (asked) | update `0x80995000` | certain: takes +0x60, asks the node whether it may have the box, and clears it |
| BoxCursorNode +0x18 button, +0x20 screen; Screen +0x20 ScreenMgr, +0x16e state (2 open) | node's test `0x80994b80` | certain |
| Screen +0x28 layout, +0x60 DrawInfo, +0x80 node list | constructor of a node `0x809989e4`, draw `0x80983234` | certain for the list's shape; the layout and DrawInfo by the matching user (29 of 30 words) |
| AnimButton +0x20 layout, +0x40 flags, +0x58 hit pane | constructor `0x829f2f20`, node's test | certain; that 0x20010 is "usable" is TotK Recomp's, bit 4 read in the node's test |
| Pane +0x18, +0x50, +0x58, +0x59, +0x5b, +0x70 | constructor `0x81143000`, matrix `0x81144580`, box `0x82a00c00` | certain |
| Layout +0x18 root, +0x28 size, +0x30 name; DrawInfo +0x10, +0x50 | `0x81132120`, `0x81139688`, `0x80294490` | certain |
| The layouts' names (`AppMap_00`, `AppMenuOverlay_00`, `ShortCut_00`, `MessageDialog_00`, ...) | the game's layout archive | they exist; which are open when is TotK Recomp's finding, **not seen here** |

**Fail safe.** The words of the code above are compared once; another build or a patched one leaves it all off (`menu
mouse: the game's menu code is not the one expected`). Every pointer is checked with `hos_mem_region` before it is read; a
screen, node, button or control needs a vtable in the image and its back pointer; the node list must hold together both
ways. The three writes happen only after the control, the screen and the node are checked again. The game's control then asks
the node itself, so a move the game does not allow is dropped by the game.

**What cannot act in the world.** While a menu has the pointer the captured buttons do not count, so the left button is no Y;
back in play a button still held waits until it is let go. On the map a press keeps the meaning it began with and is
nothing once the map closed. A click's button is held 80 ms and three presents (400 ms at most).

**A controller's player** sees no change: the pointer comes only while the mouse or the keys were used last (`kbm_last`;
the mouse's own use is `hos_mouse_hand_ns`). A left click in a menu also takes the mouse for play once the menu closes: the
click that did so before was often the one on the title.

## Checked without the game

- `tests/test_totk_menu_mouse.py` (new; there was no such file, so nothing to fail before): the window's point on the
  picture at 16:9, 21:9 and 32:9, the hit test, stale hit panes, a scaled and a y-down draw transform, the three writes and
  that nothing else changed, clicks, the wheel, the dead zone, the map, dialogue, and 20 refusals with no write. With each
  of eleven checks or signs of the file broken in turn the test failed.
- `tests/test_input_background.py`, case `totk-menu`: through the real `read_input`: no Y and no camera under a menu, no
  click carried into the world, the map's stick and buttons, which device was last.

- The Insert menu's own tests (`cargo test -p modtool`) time its script, and on this PC with other builds running they failed
  twice (11.2 ms and 21 ms where 6 are allowed) and passed once it was quieter; `every_example_passes_its_tests`
  (`seven-rupee`) failed once, cause not looked into, and passed on its second run, as on `main`'s commit.

## Not proven without a run

- Everything on the screen: that these screens have the focus box and names above in the Switch 2 Edition, that each entry's
  box is where it is drawn, that the wheel's pushes are one entry a notch, that the map zooms by the right stick's y.
- ZELDA NOTES Setting's own screen; the title before its list shows.
- The writes are made on the thread that reads the pad, as TotK Recomp's are, while the game may update the box on
  another. The game's own node test guards the node; a tear is not possible (8-byte stores), a lost request is asked again.
- Left out: a click on a button prompt, the tabs of other pages than the inventory's, and pages by the wheel.
