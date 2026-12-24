# Branch fix/rows: the Insert menu and the guide say what TotK has

The Insert menu came with Ocarina of Time. Written 2026-12-24. Nothing here was run in the game.

## 1. Rows that do nothing in TotK

**The fault.** Every setting of `game/mods/*/mod.toml` was followed to the code that reads it. Three kinds did nothing:

- **Rows of built-in mods that never start here.** Their hook sites have no place in build `6fc84352`, so the loader holds
  the mod, but its rows stayed in the menu. A built-in Rust mod's `[game] builds` was not looked at either (grass).
- **Rows of area mods whose reader is Ocarina of Time's**: the site or the read behind them is that game's.
- **Pages left with no row**, their links still there.

**What changed.**

- `game/crates/api/src/loader/mod.rs`: a held built-in mod's rows are hidden (`set_shown`), and a built-in mod written for
  another build is held, as a player's mod is. Its settings then read as their defaults, so an old settings file does nothing.
- `settings_host.rs`: Record input's state is the recordings' own, which said it is shown whatever its `hideWhen`.
- `hideWhen` on the rows below, each with why. `TOTK_DEAD_CHOICES`: "Controller sounds" of Controller headphones.
- Links to empty pages hide with a row of their page (`layout.ts` `shownWith`).
- Texts that spoke of what TotK does not have, in English and the 13 translations: "Dynamic resolution" is **Game's own 3D
  size** (On: the 3D at 75 % of the output, chosen once at the start; nothing about it is dynamic in TotK), the Quality
  preset's Sharpness and Shadow resolution, the Upscaler's Anti-aliasing row, Stick range's roll, the frame rate cap's
  Gohma, the launcher, the controller speaker (the page is **Controller headphones**).
- `gpu/vk/vk_drs.cpp`: the renderer's own dynamic resolution is off in TotK. It stepped a scale that no longer reached the
  3D, only the samplers' detail bias. `RX_VK_DRS=1` steps it as before.
- `game/mods/cheats/src/system_mod.rs`: Enable cheats, on in an old settings file, does nothing in TotK.

**The rows hidden** (by mod; a mod's name alone: all its rows):

| Mod | Rows |
|---|---|
| camera-centering, sprint-walk, save-slots | Disable camera centering; Walk mode, Walk speed, Sprint; Autosaves to keep |
| skip-title, text, area-names | Skip title screen, Skip opening; Text speed, Text size; Area name banner (held, and gone from the menu, before too) |
| controller-speaker, damage, discord | Controller speaker and its twelve kinds of sound; Damage taken; the Discord status page (the same) |
| shadows, grass | Shadow resolution (the old one), Steady sun shadows, Tree shadow smoothing and bound, Character and Sun shadow bias; Grass distance (the old one) |
| widescreen | Ultrawide menus, Fill title screen, HUD layout, the nine placement rows, Reset HUD placement |
| fog | the Volumetric Fog page |
| audio | Microphone gain, Test microphone, Speaker volume, Controller sync |
| cheats | the 89 rows of Debug > Cheats and its Inventory pages (the Cheats tab's are TotK's and stay) |
| controls | Camera speed, Mouse aim sensitivity |
| developer | Skip Upscaler Wait (in graphics), Record input, Drift correction, Stop playback, Last recording |
| graphics | Dynamic res. min., the Simulated turf page (five rows) |
| interface | Command palette key (nothing reads it since the game side is in Rust) |
| links | Discord status, Debug > Cheats, Volumetric Fog, Simulated turf, Play recording |

**Checked by** `tests/test_totk_rows.py`: works out which rows are shown in TotK as the game does and holds them to a list,
each with the file that reads it. A row a later merge brings fails it until someone has looked. It also finds pages without
rows whose link stays. On main it names 107 rows. The held mods' rows and a mod for another build have loader tests, and
Record input its own, which failed before. `menu.test.ts` has the links.

**Not proven**: that each shown row's effect is seen in the game; the list says its value is read by code TotK runs.

**Ideas** (TotK has a place for each; not built): Camera speed at `totk.orbit*`'s stick; Mouse aim sensitivity at the
`totk.aim*` loads, beside Mouse sensitivity; Sprint as a toggle of B; how many autosaves the game keeps; HUD placement.

## 2. The player guide

`docs/user/` described Ocarina of Time, Longshot's launcher and Linux. Now: the settings table has TotK's rows and no other
(`tests/test_totk_rows.py` holds the names to the menu, `menu.test.ts` the order and the cells), the notes under it say what
the rows do in TotK, the default keys are listed, and advanced, mods, ReShade, DLSS 5 and slow performance name this
program's folders and commands. The Steam Deck page says that there is no such release. "Mouse in the game's menus" was
left to the branch `menumouse`. `test_walk_key.py` now holds that the guide does not have the walk rows. The upscaler
commands were read from the builder's code and not run.

## 3. The Insert menu by controller

**What failed here** (each shown by a test that failed first):

- The Controller page: Down passed the Toggles, and a control's second input was reached only from the page's end.
  Longshot 20e6c494b: Up and Down go control, Toggle, next control. Confirm enters a control (Left and Right choose its
  input, Confirm opens the list, Back leaves). An input is no longer stepped with Left and Right.
- A mod's controller button field took a key's name, which its check then refused. Longshot b1b343bcc: it takes the button
  or chord held, once let go. Left out: its way to keep more than 16 changes of the buttons between two ticks of the menu.
- A mod's own page in the Mods tab: rows out of view were passed over, Page Down skipped them, Back left the mod from its
  sub-page, and the row with the focus was not lit. Written here after Longshot c7e5f0316, whose code hangs on many changes
  this fork does not have: the Scrolls round every slot count, Up and Down leave a Scroll only when none of its rows is
  left that way, Back is the inner page's first. **Left out:** the page Back returns to is not put back where it was
  scrolled, and Back from a mod to the list of mods lights no row until the next press.

Tests: `game-ui` (`a_focus_enter_*`, `a_pad_keybind_*`, `*_mods_own_page*`, `a_row_past_a_long_gap_*`), `menu.test.ts` (the
Controller and Keyboard pages), `modtool`'s `reachable_counts_*`, the gallery's pad Keybind. **Not proven**: a controller in
hand. No switch gives the old way back; a revert does.

## 4. Letters that vanish, and Restart now

- Longshot 149ab18e2 and ebcf095d3: the menu's letter pages were never made anew, so after many window sizes no room was
  left and letters stayed out. Five tests failed before, one at 4049x1665 with letters missing.
- Longshot 222fa286e: Windows opens a new window in front only when the process in front allows it. The closing game now
  allows its builder, which allows the game it starts. A restart confirmed with Enter closes the window as Enter is let go.
  `tests/test_restart_foreground.py`. **Not proven**: only a run shows which window Windows puts in front.
