# fix/ls-menu: Longshot's improvements of the Insert menu (2026-12-27)

The menu's commits of Longshot up to `150ebe84b`, those since `34e2fa549` and the improvements before it, ported to this
fork's menu where they fit it. The game was not started on this branch and no whole game was built. Longshot is
GPL-3.0-or-later, as this repository.

`MKWVK_API_VERSION` is 101 (`moves` last on `MkwVkPointer`): the game and the renderer must both be built again.

## Taken

| Longshot | What a player gets | This branch's commit |
|---|---|---|
| `c654d4f71` | The menu closed and opened again keeps its layout, and what the player does shows in the same frame | `9671726` |
| `f3b050b96` | An unchanged menu is not made into triangles anew each frame | `fb88236` |
| `69730ec10`, in part | No bright streaks in scrollbars and round fills; the menu opened with a controller keeps its row lit | `fb88236`, `489374b` |
| `ebb6f790f` | Fullscreen turned on from its row by a key or the controller keeps the row marked | `93ed134` |
| `f8394ad3e` | A page opened at one of its settings (a search's result) shows it, though never opened before | `7e5ecb8` |
| `e0c580fe6`, in part | Page Up and Page Down go through a long text; no key acts on a setting that is not on the screen | `3fe9715` |
| `7c3663633` | A bordered list of a mod scrolls to its very end | `81b1a6d` |
| `ab9daa448`, its behaviour | The mouse wheel over the tab titles switches the tab, one a notch | `7d80a74` |
| `dbcc6105a`, smaller | One Controls page: each control's key and button side by side, and … for the rest | `2cf39cd`, `9f73c50` |
| #4089, one part | A box that waits for a controller's button stops by itself after five quiet seconds | `d822300` |
| `3bbb30327` | The UI's cap is 4,000 nodes. The menu with every row has 1,676 at most here, so it is room, not a repair | `a940ac2` |

**The Controls page** (Controls tab > Controls). It was two pages, Keyboard and Controller, and a button was picked from a
list of 21. Now a line is the control's name, its first key, its first button and …, which opens the control's own page: two
keys, two buttons, Toggle, Clear and Reset. At the end is a link to the Mods tab's Keybinds. The settings are saved as
before. Of `dbcc6105a` not taken: Open menu, Esc, Command palette and Fast-forward as keybinds of this page (their saved
settings move to another form), and mods' keybinds on this page itself. `9f73c50` can be taken back alone; the two old pages
are then as they were.

Switches, all on; 0 is as before: `HOS_UI_KEEP` (a closed menu's layout kept, 16 roots at most), `HOS_UI_WAIT` (a present
waits at most 1 ms for the UI's thread), `RX_VK_UI_KEEP` (an unchanged UI frame's triangles kept). The log has a line
"mods: UI: cost over 600 presents in use: ...".

## Already here

`b1b343bcc`, `20e6c494b`, `149ab18e2`, `ebcf095d3`; `c7e5f0316` in a smaller form of this fork's own.

## Left out

| Longshot | Why |
|---|---|
| `a60df71f9` a setting's help and lock in a mod's own panel | 1,073 lines, for other people's mods. The Insert menu's own rows show both already |
| `524b7772a` Confirm and Back of the menu bound on their own | 597 lines in the host, the renderer and the settings' form. The menu follows the player's bindings of A and B |
| `50b4367d6` a mod's chord with the menu's button | Mods' chords here are of the Switch's controls, and Home is not one |
| `25a450038`, `973efd936`, `8c25f3538` | Windows of other people's mods: popped out, resized, their debug pages |
| `4ce12f7cf`, `399a4d1f0` | Repairs of parts this Mods tab does not have |
| `f9ea1b895`, `484c3385f` | The red Exit button: `484c3385f` writes `layout.ts` anew, which this fork changed most |
| `78fcf0d59` | A 10.7 MB emoji font in every build, for mods' texts |
| `b6075a754` | A warning on Variable Rate Shading's row, which is not here |
| `eb00c5d66` | Ocarina of Time's button pictures; this game's are `host/prompts_totk.c` |
| `e0c580fe6`, the rest | The place in a long text kept over a change of tab, and two of its tests |

## Checked, without the game

- `game-ui` 284 tests, `api` 665, `longshot-game` 238, `binds` 25, `schema` 37, `script` 94: all pass. `api`'s tests need
  `jsonschema`, whose `ahash` is not on this PC: they ran with that dependency and its one test file taken out for the run.
- `modtool`, with the menu's and the Mods tab's tests over the fake game: 268 pass, 1 fails.
  `an_animation_of_the_authors_is_kept_with_its_gltf` reads a `.bfres` example that is not in this repository.
- `tests/`: `test_ui_runs`, `test_ui_renderer`, `test_ui_pointer_still`, `test_ui_stale_keys`, `test_display_pointer`,
  `test_totk_rows`, `test_totk_menu_mouse`, `test_menu_*`, `test_i18n_complete`, `test_upscaler_rows` and others of the menu
  pass. Not able to run here: `test_ui_keys_by_keycode` (needs `sys/mman.h`), `test_walk_key` (this clang refuses an unused
  variable of the test's own C, which this branch does not touch).
- `ui_metrics`, five runs each in turns, the median with `HOS_UI_KEEP` 0 and 1: a window of 300 rows opened again 2.84 and
  0.63 ms, the pointer over a row 0.24 and 0.14 ms; a first opening, a tab's change and a text's change are the same.
  These are the UI thread's times on their own, not frame times in the game.
- Merged with main `7a10222`: one conflict, `game/crates/ui/src/core/tests.rs`, two blocks of new tests at one place. Keep both,
  with a `}` and an empty line between. `game-ui` so merged: 288 pass.

Tests not seen failing without their fix: `what_fits_inside_a_border_of_a_fraction_does_not_scroll`,
`a_scrollbar_cut_by_the_view_round_it_...`, `a_mouse_that_moved_in_an_earlier_present_is_not_still`.

## Seen in the game

2026-12-27, main `1f8ea28`, runs with the keys of `RX_VK_MENU_SCRIPT` and pictures (`HOS_HEADLESS=1`, `RX_VK_SHOT_MENU=1`): points 1 and
2 below with the keyboard's keys: the menu opened and closed three times, its page there each time but for one picture soon after the first opening; the
Controls page and a control's own page; Back page by page. "UI: cost": 0.03 to 0.04 ms median, 0.4 to 1.1 ms p99, 0.8 to 2.7 % shown a present
late. Mended since: Esc soon after Insert (`game/crates/ui/src/thread.rs`), names that ran out of their boxes. Not seen: a real
controller, a change of a binding kept over a restart, points 3 to 6.

## To look for in a run

1. Insert, several times: the menu opens at once the second time, with the right values after a setting changed meanwhile.
   With `HOS_UI_KEEP=0` and `HOS_UI_WAIT=0` beside it; the log's "UI: cost" line, and no hitch from the wait.
2. Controls > Controls, with a controller alone: Right to a button's box, A, the next button; the box left alone for five
   seconds; … and Clear, Reset; Back returns to the …. GL, GR and Home taken, Home not closing the menu meanwhile. The
   button then acts in the game, and is still set after a restart.
3. The same page with the keyboard: Delete on a box, Esc, and a key another control has (Rebind or Cancel). All lines fit
   in the Compact menu and in a long language.
4. The wheel over the tab titles; Page Down in a long page; a search's result opens at its row.
5. Fullscreen from its row with a controller: the row stays marked. The menu opened with a controller while the mouse lies
   over it: the row stays lit.
6. Scrollbars and round buttons over a bright picture: no streaks; with `RX_VK_UI_KEEP=0` beside it.
