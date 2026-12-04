# fix/input: real input and the Insert menu

Branch `fix/input` (worktree `D:\git\totk-sw2-wt\input`), 2026-12-04. Folded into `progress.md` at the merge.

## What TotK reads, and what was already there

- TotK's main imports 51 `nn::hid` functions (`docs/totk/data/totk_sw2_main_imports.txt`). 26 of them are the SDK's
  vibration classes (`VibrationPlayer`, `VibrationNode`, `VibrationMixer`, `VibrationTarget`, `VibrationWriter`,
  `VibrationNodeConnection`): sdk code, lifted, which ends in the host's `SendVibrationValue` and the `detail`
  vibration calls (the play log's `vibration #...` lines). The host had HLE for the rest except two, which the
  builder stubbed: `GetKeyboardState` and `GetMouseStates`.
- A run with `HOS_HLE_STATS=1` (input-1) shows TotK calls `InitializeKeyboard` and `InitializeMouse` once each and
  **never** `GetKeyboardState` or `GetMouseStates`. So the Switch 2 Edition reads no keyboard or mouse of its own (and
  no Joy-Con 2 mouse: the SDK gives no other mouse import). It reads Npad No.1 as a Pro Controller
  (`GetNpadStates`, FullKey, lr `0x80208ca4`), six-axis states (it asks for 2 handles) and vibration.
- Longshot's keyboard and mouse were never stubs in the sense that mattered: `host/nn_hid.c` maps them onto the
  controller (bound keys to buttons and sticks, the mouse as the right stick, its buttons as keys), and its default
  key layout is already TotK Recomp's `input_map.c` (WASD, arrows/IJKL camera, Space X, E A, Shift B, Q L, R R, Z or
  right mouse ZL, X or F ZR, left mouse Y, Ctrl LS, C RS, Tab Plus, M Minus, 1-4 the d-pad, Caps Lock walk). TotK
  Recomp's extra defaults (T as Y, G as a shake) are not carried over.
- The Insert menu's Controls page reaches the hid generically: the bindings are the game's options lines
  (`binds_load` through `game_options_key`) and the page's rebinds call `hos_bind` / `hos_rebind_control`; Mouse
  sensitivity, inversion, Keyboard (On/Auto/Off), Controller in background and Motion controls are `HOS_SETTING` reads.
  `system/controls` starts on TotK (the play log), so all of these apply to TotK as they do to OoT.
- The SDL path (`host/pad_sdl.c`, read in the builder and handed over) was code-reviewed, not run with a pad (none here):
  buttons by position, sticks through `hos_filter_stick` and the Stick range, rumble from the HD values
  (`rumble_map`), gyro and accelerometer into `HosMotionState` handed out by `GetSixAxisSensorStates` (newest first,
  sampling numbers moving on). Nothing in it is OoT's. One OoT-shaped rule stays: `GetSixAxisSensorHandles` reports 3
  handles when 2 are asked (only 2 written); harmless for TotK, which only passes the handles back. The user's play
  log shows an XInput pad through SDL with TotK's rumble reaching it.

## What changed

1. **`GetKeyboardState` and `GetMouseStates`** are HLE now (`host/nn_hid.c`, layouts in `host/hid_kbm_states.h`):
   the SDK's 0x30 and 0x28-byte states, no device connected, a moving sampling number. The PC's keyboard and mouse
   stay the controller's: handed to the game as its own devices too, a key would press two things. TotK does not call
   them today; the stubs wrote nothing into the game's buffer.
2. **Scripted keyboard and mouse for tests** (`host/nn_hid.c` `script_devices`, names in `host/hid_script_keys.h`):
   `KEY_<name>` in `HOS_INPUT_SCRIPT` / `HOS_INPUT_LIVE` holds a key (`KEY_W`, `KEY_SPACE`, `KEY_LBUTTON`, `KEY_#<code>`;
   up to 4 per press, `KEY_W+KEY_D`), and `MX=`, `MY=` move the mouse. From the first `KEY_` (or with
   `HOS_INPUT_DEVICES=script`) the run is the script's alone: `key()` reads the script's keys and never
   `GetAsyncKeyState`, no controller is read, the window counts as in front and the mouse as captured. The keys then go
   through the same bindings, walk, sprint and mouse-stick code a real keyboard and mouse do. Nothing types into any
   window (no SendInput); the user's keyboard and pad never reach a test run.
3. **Mouse camera Native on TotK**: Native turns OoT's camera through the `camera.update` hook, which TotK's build does
   not place. On main it fell back to the stick each read (and logged `mouse native: on`); now TotK's build takes the
   stick path directly and says so once (`hid: Mouse camera Native is Ocarina of Time's camera hook ...`).
4. **The Insert menu says why it closed** (`gpu/vk/vk_menu.cpp` `close_why`): `menu: opened`, and
   `menu: closed (<why>)` with Insert / the pad's menu button, Back and Start together, F1, Esc, Back the page did not
   take, the game asking (LS_ACTION_CLOSE), a mod's prompt answered, a playback starting, Restart now, a debug page.
   A Back from the hosted page also logs its input (`gpu/vk/vk_ui.cpp`: `vk: UI: Back the page did not take: back to
   the menu (input: nav, controller held, back button, keys, mouse pressed)`).
5. **`system/text` held on TotK** (`game/crates/api/src/loader`): `native_not_here` became `sites_not_here(id,
   listed)`, used for built-in script mods too. A script mod whose own `sites.toml` defines sites is held in a build no
   table names, as a Rust one is. Run input-1: `mods: system/text: not loaded: not available for your game version`.
   Only `system/text` owns sites among the script mods; the others (area-names, damage, fov, heart-containers,
   skip-title) still start and ask the core's sites.

Tests: `tests/test_hid_script_input.py` (new: the key names, the two states' layouts and that nothing is written past
them, and the wiring: `key()` never reads the real keyboard in script mode, `read_input` reads no pad, `mouse_stick`
takes the script's motion as captured); `api` loader test
`a_built_in_script_mod_whose_own_table_has_a_site_is_held_in_a_build_the_tables_do_not_name`. Five fixtures that cut
`key`, `read_input`, `mouse_stick` or `pads_read` out of `nn_hid.c` got stubs for the new names
(`test_keyboard_option`, `test_walk_key`, `test_input_background`, `test_mouse_stick`, `test_pads_after_menu`).
`run_all --changed main`: all pass but `test_parity_gates` (known) and `test_env_on` (`HOS_TOTK_NX_GOB` read with
atoi in `host/totk_textures.c`, older than this branch). `cargo test -p api --lib -- loader`: 101 passed.

## Runs (profile-totk, pristine test save, Continue `22:A,26:A,30:A`, `HOS_INPUT_FRAME_CLOCK=1`)

| Run | Input | What it showed |
|---|---|---|
| input-1, 150 s | `KEY_W` at 45 s, `MX=60` at 50 s, `RX_VK_MENU_SCRIPT=85:INS`, `HOS_HLE_STATS=1` | system/text held; `GetKeyboardState`/`GetMouseStates` never called; the menu opened at 85 s (`menu: opened`) and stayed open to the end with no input: **nothing closes it by itself while no input arrives**. Link did not move: the keys came during the shrine's entry title, and the mouse did nothing (Native on in the profile and the first gate left the stick path off: fixed) |
| input-2, 120 s | `KEY_W` 48 s, `LUP` 57 s, `KEY_W+KEY_D` 61 s, a temporary input trace | **the W key runs Link down the shrine's stairs** (shot 3060), W+D forward-right (3840); the trace showed the left stick at 32767 from the keys |
| input-3, 105 s | `MX=40` 50 s, `MX=-40+MY=-20` 54 s, `KEY_SPACE` 57 s, `KEY_LBUTTON` 59 s | **the mouse turns the camera** (about 180 degrees between shots 2970 and 3090); the right stick from the mouse, Space as X (0x4), the left button as Y (0x8) |
| input-4, 100 s, the final build | `KEY_W` 48 s, `MX=40` 52 s, `RX_VK_MENU_SCRIPT=75:INS,85:INS` | Link down the stairs and the camera turned back on him (shot 3240); `menu: opened`, then `menu: closed (Insert, or the controller's menu button)` at the second Insert and at no other time; system/text held |

## The Insert menu that closes by itself: what is known

- Ruled out with no input: in input-1 the menu, opened through the Insert key's own path (`RX_VK_MENU_SCRIPT`),
  stayed open 65 s with the window in the background. So it is not the game, a mod, the prompt logic or a timer: it is
  an input. (Focus loss closes nothing either: `WM_KILLFOCUS` only drops the mouse capture.)
- The strongest candidate, from the code: with the default bindings the pad's buttons are **by position** (Switch A is
  the right face button, B the bottom). The menu's confirm and back follow A and B (`menu_keys::confirm_back`), so on
  an Xbox pad **Xbox A (bottom) is Back** and closes the menu, Xbox B confirms. A player who presses A to pick a row
  closes the menu at once. The same holds in the game itself (Xbox A is TotK's B). The Controls tab's Layout preset row
  (`system/controls` `layout_preset`: Nintendo (Def), Xbox / PC, Swap Face, Switch 2 Pro) swaps them: Xbox / PC puts A at
  the bottom.
- With this branch the next play log says which: `menu: closed (Back: the page did not take it ...)` preceded by
  `vk: UI: Back the page did not take ...: controller held 0x.., back button N` names the button. **Needs the user**:
  open the menu in play once with this build and look at those two lines (or tell an agent to). If it is the bottom
  button, the fix is a decision: switch the default layout to the Xbox one for Xbox pads, or keep the Nintendo positions
  and say so in the menu's prompts.

## Left, and where to look

- A controller run (buttons, sticks, rumble, gyro aim and Ultrahand rotation through six-axis) needs a pad on this PC.
- The bridge's `key` and `pointer` commands are Linux-only (`host/control.c`); the script's `KEY_`/`MX=` cover the
  Windows tests. A bridge `key` on Windows could set the same `script_keys`.
- TotK Recomp's `mouse_direct.c` (73 sites: the mouse turning TotK's camera directly, aiming without the stick's curve)
  and `camera_speed.c` are not ported: the mouse is the right stick (mouse panning), which works but keeps the game's
  stick acceleration.
- The menu's Mouse camera row still offers Native on TotK (it does what As the stick does there).

The user's decision of 2026-12-04 (TotK only; OoT need not keep working) came after this work: nothing here spends work on OoT, and the TotK-only rule (Native as the stick) stays behind `hos_game_is_totk()` for upstream merges.
