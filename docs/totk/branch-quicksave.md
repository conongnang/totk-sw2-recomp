# fix/quicksave: quick save and load, the play time line, Discord

Branch `fix/quicksave` (worktree `D:\git\totk-sw2-wt\quicksave`), 2026-12-04. Continues `branch-hostfeat.md`'s "What is
left": TotK Recomp's quick save and quick load in the Switch 2 port, the play time shown in the Insert menu, and what
TotK's Discord status could show.

## What changed

| What | Where |
|---|---|
| Quick save and quick load | `host/totk_quicksave.c` (new), its call in `host/nn_hid.c` `npad_states`, `hos_hid_key_down` (new, beside `game_in_front`) |
| The slot a commit wrote, the quick load's slot reads | `host/nn_fs.c`: `hos_fs_save_commits`, `hos_fs_save_read_from`, `hos_fs_save_read_from_hits`, a line in `save_publish` and one in `OpenFile` |
| The two keys | `game/mods/controls/mod.toml`: Quick save key (F6) and Quick load key (F7), `keybind` rows in Controls > Keyboard + Mouse, `abi = ["host"]`; `game/settings_abi.h` and `host-sys`'s `settings_abi.rs` regenerated (`schema-gen`) |
| The Play time line | Gameplay tab, above Bug report: the menu's own line `play_time` (`game/mods/menu/src/layout.ts`, `rows.tsx` `PlayTimeLine`), from the settings host's status `playMinutes` (`settings_host.rs` `status_json`, `host_sys::features::playtime_seconds`, `hos_playtime_seconds` in `host/game_host.h`; `ffi-gen` and `schema-gen` regenerated `ffi.rs`, `game.h`, the mod API's reference) |
| Translations | the four row texts and the line's label, help and `%d h %02d min` in the 13 languages of `game/mods/menu/strings/` |
| Discord | nothing (below) |

## The sites (Switch 2 main `6fc84352`; Switch 1 1.4.3 from TotK Recomp's `runtime/quicksave.c`)

Found from the node's name, `OneShotAutoSaveMgrRequestAutoSave` at `0x82d23bc0`: its one reference is an `adrp`+`add`
in `0x825d8800`, the node class's name getter (a vtable slot at `0x83939208`); the execute is beside it, `0x825d8740`,
which reads the root, gets component 10, casts it and calls the request with 4, as 1.4.3's does. These are calls from the
host (`game_call`), not hook sites, so they have no rows in the site table; the code is checked word for word before the
first call (`totk_quicksave.c` `expect`: the node's two `mov w1, #imm; bl` pairs, the request's state test and flag
write, the check's timer test), and quick save stays off with a log line when anything differs.

| What | Switch 2 | Switch 1 1.4.3 |
|---|---|---|
| The node's execute | `0x825d8740` | `main+0x24fed3c` |
| The game's root (GOT entry; root = `[[got]]`) | `0x83ac2e28` | `main+0x395dc70` |
| Component getter (root, index) | `0x803d815c` | `main+0x89f9b0` |
| AutoSaveMgr's type (for the cast) | `0x80c6282c` | `main+0xc1e348` |
| "Would it autosave now" (mgr, kind, 0) | `0x80275e84` | `main+0x513ab8` |
| The request (mgr, kind) | `0x820401a4` | `main+0x1f8ed24` |
| Fields | timer `+0x150` (float, vs FLT_EPSILON), state `+0x1a0`/`+0x1a4`, request byte `[+0x128]+5` bit 0 | the same |

## How it works

See the header of `host/totk_quicksave.c`. In short: F6, in the world, asks the game for one of its autosaves (kind 4,
the wait after the last autosave skipped); `nn_fs.c` reports the slot folder the next commit wrote and it is copied to
`<saves>/modstore/quicksave/slot` (through `slot.new`, then moved). F7 presses Plus, R twelve times, Down, A, A, Up, A
through the pause menu's Load, counted in the game's presents (the "Load save data?" question opens on Cancel); before the last A the slot reads are redirected to the quick save's folder, so
the game loads it whichever slot the list offered first. The redirect ends 10 s after the quick save's last read (at
most 120 s).

## Runs

All from `profile-totk` with `-Pristine` (the test save put back; the quick save under `saves\modstore\quicksave` is
not part of it and stays between runs), the frame clock on (`HOS_INPUT_FRAME_CLOCK=1`), scripted keys (`KEY_F6`,
`KEY_F7` in `HOS_INPUT_SCRIPT`), Kakariko (`22:A,26:A,29:B,32:DOWN/300,35:A,38:A`) or Hyrule Field (two DOWNs).

| Run | What it showed |
|---|---|
| qs-1, Kakariko, F6 at 72 s, then the pause menu's Load list by script | `quicksave: autosave requested`, the game's own "Saving..." icon in the picture, `fs: save: published 3 files`; **the Load list's first entry is the new autosave, "12/04/2026 2:02 PM Kakariko Village", with its thumbnail**. The copy failed (`error 18`: `CopyFileA` refused to the confined game) |
| qs-2 | the copy works (files read and written by hand): `quicksave: saved: the game's autosave in slot_00 (0.3 s after the key)`. Quick load's presses went into a dialogue: the script's walk had taken Link onto a stall (a test's mistake) |
| qs-3 | a Blood Moon started at the load (the host's resource-memory bug, `game: MSF` R, fixed on main: cherry-picked here as `e51458c1`, `c102e7ca`) |
| qs-4 | Hyrule Field: the System tab reached, but the wall-clock presses came while it was still sliding in; the list opened late and the last As were spent |
| qs-5 | presses counted in presents: the list and "Load save data?" reached, which opens on **Cancel**: the last A cancelled |
| qs-6 | built before the cherry-pick: `game: MSF` again, the game held the autosave back (`the request is withdrawn`) |
| **qs-7** | with the fix and Up before the last A: quick save in slot_00 (0.3 s); quick load through the menu; `fs: quick load: slot_00/progress.sav read from ...\modstore\quicksave\slot\progress.sav` (6 reads: `direct_file_save_related.sav`, `progress.sav`, `footprint.sav`, twice each); `slot reads go to the save again (the load is over, 6 files read from the quick save)`. Link is back where F6 was pressed (the map's coordinates 0565/0239 against 0553/0244 after walking away; the clock back from 6:45 to 6:40 PM) |

Checks: `run_all --changed main`: 118 passed, the two known failures (`test_i18n_complete`'s preset names, unchanged
count; `test_no_game_title`). `longshot-builder mod test game/mods/menu`: 64 passed. `cargo test -p api --lib
settings_host`: passed. New FROZEN keys `quicksave_key`, `quickload_key` in `tests/test_menu_ini_keys.py`; stand-ins
for the new calls in `test_input_background.py` and `test_vcore_fs_open.py`.

The Play time line was not looked at in a run (the runs' screenshots are the game's picture, not the menu); the menu's
tests lay it out and draw it on the Gameplay tab.

## Discord (not changed)

TotK Recomp's `runtime/discord_rpc.c` reads nothing of the game: its status is the game's version, the port's and the
elapsed time. So there is no Switch 1 site to find again for the region, hearts or Depths/sky. Longshot's
`system/discord` already shows, for TotK, its no-location form (the version) with the elapsed time, which is what TotK
Recomp shows. A TotK status needs new research: the player's life (Atmosphere cheat files for 1.4.3 walk pointer chains
to it, which would have to be found again in the Switch 2 main), and the area name (the HUD's area banner text or the
map's current area id). Then a `game.state()`-like read for TotK in the Discord mod (`game/mods/discord/src/main.ts`
`look`). Left.

## What is left

- **Quick load looks at nothing on the screen**: it presses by frames. In a dialogue, a cutscene, or with a menu
  already open, its presses go where they land (B, Plus or A on the wrong screen; nothing is written: the slot reads are
  redirected only, and end 10 s after the quick save's last read or 120 s after the presses). TotK Recomp checks the
  game's UI (`menu_ui_focus`, `PlayerStatus_00`, `LoadingFade_00`): reading those panes in the Switch 2 build would let
  quick load start only in play and follow each screen. Quick save needs none: the game's own check says no in a
  cutscene, an event or a fight (`quicksave: not now: ...`).
- **No message on the screen**: the game's own "Saving..." icon shows for a quick save; a refusal or quick load's
  failure is in the log only (Longshot has no toast from the host).
- **The picture is not held** while quick load presses through the menu (TotK Recomp's `gfx_present_hold`): the pause
  menu and the list show for about 15 s of frames.
- The menu's frames (Plus 100 presents, the tab slide 150, the list 180, the question 120) are from these runs at 60
  fps; at a higher frame rate cap they are shorter in time and may need to be longer.
- Quick save replaces the oldest autosave slot, as any autosave does; the copy keeps the quick save even after the
  game overwrites that slot later.

## Decisions to note

- The keys are the switch: no separate on/off row (TotK Recomp has one, off by default). F6 and F7 by default; Delete
  in the row clears a key. They reach the game only as quick save and quick load.
- `game/settings_abi.h`, `ffi.rs`, `game.h` and the mod API reference were regenerated (`schema-gen`, `ffi-gen`):
  `game.h` and two reference pages also took changes from main that had not been regenerated. Other branches adding
  settings will conflict in `settings_abi.h`: rerun `schema-gen` after the merge.
- Cherry-picked from main, at the orchestrator's word: `f970c1d7` and `bdedb4b9` (FreeAddressRegion, the Blood Moon at
  loads).
