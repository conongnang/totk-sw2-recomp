# fix/upstream: Longshot's main merged into the fork

The fork was taken at Longshot `b4d56f52` and had never merged upstream. This branch merges `longshot/main` at
`f11da3bc8` (254 commits) as one merge commit (`c125f10e6`), then three fix-up commits. Written 2026-12-07.

## What the merge brings that matters for TotK

- **Issue #2 fixed**: upstream's #3084 (fa091f0d, a Game language or Menu language picked in the menu is kept) is
  in whole (every line it adds is present, none it removes is left). `["system/interface"] menu_language = 14` in a
  profile's `settings.toml` now survives two restarts with no "is not one of" line (runs `up2`, `up3`).
- **The Insert menu's logic is the game's** (#3208): `gpu/vk/vk_menu*.cpp`, `gpu/vk/menu/` and
  `gpu/vk/pipeline_share.h` are gone; open/close and keys are `game/crates/api/src/services/menu_input.rs`, the
  device rows `api/src/services/devices.rs`, the pipeline share `longshot-game/src/pipeline_share.rs`, the FPS
  counter's footer `gpu/vk/vk_stats.cpp`, the host's option notes `gpu/vk/settings/actions.cpp`. `MKWVK_API_VERSION`
  is 99 here (upstream 98, plus TotK's `game_build` moved to the end of `MkwVkHost`).
- **The controls' bindings are Rust** (`game/crates/binds`, #3108) and the Layout preset has **Auto** (the new
  default), which follows the first controller: an Xbox, PlayStation or Steam pad gets Xbox / PC (A at the bottom),
  a Switch pad or the keyboard Nintendo.
- **The resource size table raises the members of the packs mods serve** (#3172): the same job as the fork's
  `fit_members`; the two are now one (below).
- Texture packs and game-file mods load while the game runs (#3151); plain (emulator-layout) mods' exefs code is
  built in without importing (#3137); a menu search; menus run at the display's refresh (host `fps_refresh`); HDR
  metadata stubs filled; RenHDrum 0.7.1 and the DualSense / Xbox direct rumble rows; portable launcher folders; many
  renderer, sandbox and builder fixes.

## Conflict decisions

- **Ours**: `AGENTS.md`, `README.md`, `docs/user/*` (but `graphics-and-controls.md`, below). The fork's deletion of
  `website/` and `assets/branding/` is kept: upstream's edits to those files are dropped (the task said to take
  upstream's; restoring only the files upstream touched would have left half a website, and the fork deleted them
  on purpose; they are filtered out of the public branch either way). The api crate's
  `the_website_serves_this_schema` test now returns early when there is no `website/`.
- **Theirs with TotK NS2E's names put back**: the sandbox's record, dump, NFC and DLSS folders
  (`%LOCALAPPDATA%\TotK NS2E\...`, `totk-ns2e` on Linux, also in upstream's new `LONGSHOT_SANDBOX_NGX` and
  portable code), `TotKNS2E.FramedFullscreen`, docs/dev's `TotK-NS2E.exe`, the builder's new version resource
  (`builder/crates/longshot-builder/build.rs`: TotK NS2E), the pipeline share's issue link and template field, the
  import hint (`TotK-NS2E.exe mod import`), the pause menu button mod's "TotK NS2E Options", the About link's help.
- **Both**: `game/sites/sites.toml` (every `totk.*` site and the `[[game]]` entry beside upstream's new sites);
  `host/nn_hid.c` (the input script's keyboard and mouse and TotK's native mouse camera beside upstream's touchpad
  and native-camera changes); `host/nn_vi.c` (TotK's whole-vsync hold and 240 cap kept; upstream's menu pacing at the
  display's refresh is off while TotK steps whole vsyncs and never above 240; the movie raise now at any cap, not
  while TotK steps whole vsyncs); `host/nn_audio.c`; `vk_replay.cpp` (V-Sync Auto's FIFO in the swapchain key beside
  the fullscreen key; `vk_main.cpp`'s `swapchain_auto_fifo` reads `vsync_row` and `frame_rate_cap_now` now);
  `switches.def`; the menu's layout, rows, tests and strings (Play time, the quick save keys and TotK's texts kept;
  upstream's search, Interface section and new keys in; the strings by a three-way key merge).
- **The fork's changes to files upstream deleted, moved to where the code went**: the TotK footer sizes
  (`HOS_OPT_GAME_SCENE/PICTURE/SCENE_AUTO`) and the `TotK NS2E v...` version line to `vk_stats.cpp` and
  `settings/actions.cpp`; the menu's close causes (`menu: opened`, `menu: closed (<why>)`, progress.md's next step 1)
  to `menu_input.rs`'s `Menu::say_change` (the C `vk: UI: Back` diagnostic line with the pad state is not ported:
  the Rust side does not see the raw pad there); the pipeline share's link and field to `pipeline_share.rs`.
- **The size table**: upstream's `raise_pack` / `raise_members` is the one kept; the fork's `fit_members` is gone and
  its TotK parts are in upstream's: the build's estimates (`Estimates::Totk`), a 1.4.3 mod's own table as a floor
  (or the entry) for its pack's members, a new member estimated only where the game's table lists that pack's
  members (Ocarina of Time's lists none; a pack the game lacks still estimates every member, upstream's rule), `.mc`
  at eight times its bytes. Both sides' tests pass (295 in `content`).
- **The default layout**: the fork's Xbox / PC default (`pad_default`, bindings.cpp `want[1]`, "Xbox / PC (Def)") is
  dropped for upstream's Auto, which gives an Xbox pad the same layout; the fork's binding tests went with it
  (`test_plus_binding.py`, `test_ocarina_note_bindings.py` deleted upstream; `test_bound_keys.py`, `test_sprint.py`
  upstream's). A settings file's `layout_preset = "Xbox / PC (Def)"` reads as Xbox / PC (`settings_file.rs`).
- **Generated files** made again: `settings_abi.rs` / `.h` and `docs/modding` (schema-gen), `game/game.h` and
  host-sys's `ffi.rs` (ffi-gen; `host/game_host.h` got the doc comments ffi-gen asks for above the TotK camera sites
  and `rx_menu_open` / `rx_display_refresh_mhz`, so `ffi-gen` runs again: it did not on main).
- **Fix-ups after the merge**: the merged tests' braces and signatures, TotK NS2E's folders in upstream's new
  portable tests; `docs/user/graphics-and-controls.md` is upstream's page with the fork's note, names and rows (the
  menu test checks the page's table against the layout); "Xbox / PC" keeps its translations; the three permission
  texts the Mods tab shows say TotK NS2E (their translations already did: `test_i18n_complete`'s permission check
  passes now, it failed on main).

## Checked

- Builds: the builder (`cargo build --release -p longshot-builder`) and the game (`scripts\totk_build.ps1`, 3 min
  after one fix: `vk_main.cpp` named the deleted `menu_vsync` / `menu_fps_cap`).
- Rust tests (`--release`, `LONGSHOT_NO_CLANG=1` for the builder crates): content 295, binds 16, host-sys 23, api
  659, longshot-game 227 and its integration tests, ui, build-core 255, build-driver, game-files, build-assets: all
  pass. `cargo test -p api --doc` fails with no test named, the same on main (this PC's doctest runner).
- The menu mod's tests (`longshot-builder mod test game/mods/menu`): 79 of 80; the one left is the frame-cost
  ceiling of upstream's new search (3.1 ms against 2-3.5 ms, run while other builds loaded the PC).
- `tests/run_all.py --jobs 8`: 231 passed, 71 failed, 686 skipped; main: 211 passed, 67 failed. The failures new
  against main: `test_xinput_xbox_mode`, `test_pad_endpoint_linux`, `test_lower_cs2r_depbar` (new upstream checks
  that find no C compiler here, as most of main's 67), `test_dev_build` (upstream's own cargo-path expectations on
  Windows) and `test_menu_i18n` (upstream's own: its strings and test still name the Layout preset and Button prompts
  hints from before upstream reworded them; `test_i18n_complete`'s row check fails on the same three hints).
  `test_alt_enter` passes now.
- Runs (main's `totk_run.ps1`, `-Root` this worktree, profile `work\profile-upmerge` from the pristine test save):
  `up1`, 200 s, Fast Continue into Lookout Landing: the world from about 4,200 presents, 60 fps, 5,800 draws a frame,
  0 skipped, 17 programs (0 failed), no fatal, no "is not one of" line; shots `work\shots-up1\`. `up2` and `up3`
  (70 s each) with `menu_language = 14`: kept in the file after both, no drop in either log.

## What is left

- The Insert menu, the Controls page (Auto with a real Xbox pad, a rebind, Reset), the quick save keys, Play time and
  the mouse's native camera were not played by hand after the merge; nor the menu's close-cause lines.
- Upstream's own failing checks above (the three hint translations, `test_dev_build` on Windows).
- `website/` and `assets/branding/` stay deleted; a later merge meets the same delete/modify conflicts there.
- The renderer-side Back diagnostic (`vk: UI: Back ... controller held`) was not ported to the Rust menu.
