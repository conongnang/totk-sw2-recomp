# host/: the standalone runtime

A fork of the Horizon OS layer of NotRexed's a64-kit (`hos/`, TOTKPort commit `e88744a`, 2026-10-31), the runtime
that runs Tears of the Kingdom natively. It replaces the Nintendo SDK at the `nn::` boundary: an
`HLE(<mangled name>)` function here stands in for that SDK function wherever the game calls it
(the builder binds the game's calls of them to the host: builder/crates/build-driver/src/hle.rs). The rest of the SDK runs as lifted code.

Taken unmodified except as noted:
`hos.h`, `hos_main.c`, `hos_mem.c`, `hos_thread.c`, `hos_svc.c`, `hos_hostcall.c`, `nn_os_sync.c`, `nn_fs.c`,
`nn_hid.c`, `nn_libc.c`, `nn_diag.c`, `nn_applet.c`, `nn_audio.c`, `nvdrv.c`.

mkw-recomp's changes:
- **The guest window.** It is 64-bit, 512 GB, reserved whole. The image sits at Eden's `0x80000000`, the address the
  code was lifted for. The heap starts at 64 GB, and address regions grow down from 512 GB (`hos.h`). The runtime
  commits what it hands out (`hos_commit`), and `mkw_glue.c` commits anything else on first touch. TOTK's whole
  4 GB window was committed up front.
- `hos_main.c`: the image base comes from `gen/image.c`.
- `hos_mem.c`: the default memory size is a Switch 2 application's 9809 MB.
- `hos_svc.c`: MKW's program id, and the code region at the image base.
- **Graphics.** `nvn_native.c` is TOTKPort's native NVN layer for NVN2: the Switch 2 driver's device limits (read by
  running its nvnDeviceGetInteger under Unicorn), GPU addresses over the 64-bit window (identity below 1 TB, virtual
  pools above), program builders, native images, sparse tile layouts; procs it lacks log their first call and answer
  0 (`HOS_NVN_STRICT=1`: stop, as in TOTKPort). `display.c` is TOTKPort's window without its emulated-GPU fallback.
  The replay was `gpu/render` (see `gpu/PROVENANCE.md`); it is the Vulkan back end in `gpu/vk` now, with `gpu/render`
  as the fallback (`host/rx_backend.c`). `nn_vi.c` is MKW's own, with the window's frame pacing.
- **Virtual cores** (`hos_thread.c`): on by default with six cores; a waiter's request reaches a holder at its next
  loop header too (`mkw_glue.c` `a64_poll`), and equal-priority holders yield after a 2 ms slice.
- **Left out:** files bound to TOTK or its Maxwell GPU: `gpu.c`, `nvn_trace.c`, `hos_prof.c`, `mods.c`, `movie*.c`,
  `nn_image_debug.c`, `totk_*.c`. `mkw_glue.c` stands in for the hooks the taken files call into them. `mods.c`
  came back later as Hookshot's `game/mods.c`: the RomFS part of Skybound's loader (`NotRexed/SkyboundTotk`, MIT).
  Its list, order and switches, the resource size table's merge (`restbl.c`, `restbl.h`) and the cheat VM (`cheats.c`)
  are after valentderah/totk-pc-recomp's `runtime/mods.c`, `romfs.c`, `restbl.c` and `cheats.c` (MIT, Copyright (c) 2026
  Valiantsin Dzerakh; its notice is in `restbl.h`), and the ExeFS patches' parse (builder/crates/game-files/src/patches.rs) after its `tools/exefs_patches.py`.
  `zs.c` reads the game's zstd files with third_party/zstd's decoder.

TOTKPort's notice for the parts taken from it is `NOTICE.TOTKPort.md` here (it came with a64-kit, which the old
builder vendored as third_party/a64-kit; its paths are TOTKPort's). The lifter's runtime (builder/rt) is after a64-kit's
`rt/`. A game build is GPL through the renderer's suyu and Eden code (`gpu/PROVENANCE.md`).

`audio_effects.c` and `audio_effects.h` (the delay, standard reverb, light limiter, biquad filter and buffer mixer DSP
`nn_audio.c` runs for the SDK's effects) are TotK Recomp's `runtime/audio_effects.c` and the limiter, biquad and buffer
mixer of its `runtime/audio_mixer.c` (github.com/valentderah/totk-pc-recomp at `ccc1bf8`; MIT, Copyright (c) 2026
Valiantsin Dzerakh), themselves adapted from MacNativeGames' `games/totk/runtime/audio_effects.c` @ `b75be8c` (MIT,
Copyright (c) 2026 MacNativeGames contributors) with algorithms from Ryujinx.Audio (MIT, Copyright (c) Ryujinx Team and
Contributors). The notices and the MIT licence text are in `audio_effects.c`, with what changed (no fatal on parameters
out of range, the limiter as a DSP object, the reverb's fifth late mode, denormal and NaN guards). The parameters
`nn_audio.c` gives them follow the Switch 2 SDK's setters, read from the game's own sdk module.

`totk_frame.c` (TotK's real-time frame step: the 5-frame mean of the present intervals between 1/240 s and 1/15 s,
written for the site table's `totk.frameStep` and `totk.globalRatio` rules, and the trampoline test's scale) follows the
method of TotK Recomp's `runtime/frame_rate.c` and its patch sets `realtime` and `bounce` (github.com/valentderah/
totk-pc-recomp; MIT, Copyright (c) 2026 Valiantsin Dzerakh), itself adapted from MacNativeGames'
`games/totk/runtime/game_patches.c` (MIT, Copyright (c) 2026 MacNativeGames contributors). It is written anew for the
Switch 2 build's sites and the host's pacing; no code is copied.

`playtime.c` and `playtime.h` (the play time kept in the profile) are after TotK Recomp's `runtime/playtime.c`
(github.com/valentderah/totk-pc-recomp at `95d97d4`; MIT, Copyright (c) 2026 Valiantsin Dzerakh), its notice and the
MIT licence text in `playtime.c`: the same rule (a second counts when the game presented with its window in front, two
at most a wake, the total in a plain-text file replaced whole), the file in the profile's saves folder (`saves/modstore/`), Longshot's own
present count and window check. `totk_quicksave.c` (quick save and quick load) and the
slot-commit and slot-read redirect in `nn_fs.c` (`hos_fs_save_commits`, `hos_fs_save_read_from`) are after TotK
Recomp's `runtime/quicksave.c` and `runtime/fs_host.c` (same repository and licence), the notice in `totk_quicksave.c`:
the same calls into the game's AutoSaveMgr (its Switch 2 addresses found again by the code's shape), the same timer skip,
withdrawal and slot copy, and the same quick load through the pause menu's Load with the slot reads redirected; the
presses here go by time, not by the game's UI. The size table's TotK estimates and pack members in
`game/crates/content/src/restbl.rs` are after its `runtime/restbl.c` (`type_factor`, `restbl_pack_raise`), under the
notice already quoted there.

`save_backup.h` (the last three saves kept as backups, included by `nn_fs.c`) has the names, order and rotation of TotK
Recomp's `runtime/fs_host.c` (`rotate_backup`, `backup_name`, `backup_cmp`, `backup_names`, at `c5b16d34`, `e95813af` and
`f0de1586`; same repository and licence, `LICENSE-MIT`), the copyright line in its header. What changed: the save folder
is copied by a thread after the Commit instead of moved by it, and the names have no milliseconds.

`swkbd_answer.h` (the software keyboard's ShowKeyboardArg offsets, UTF-8 / UTF-16 conversions, disabled-key filter and
result code, used by `nn_swkbd.c`) is from TotK Recomp's `runtime/swkbd.c` (github.com/valentderah/totk-pc-recomp at
`95d97d4`, its surrogate rules at `62b4b1b1`; MIT, Copyright (c) 2026 Valiantsin Dzerakh), itself adapted from MacNativeGames' `games/totk/runtime/swkbd_host.c`
@ `b75be8cf` (MIT, Copyright (c) 2026 MacNativeGames contributors). The notices and the MIT licence text are in the
header, with what changed (no window: the answer is a switch, the game's initial text or a default name).

`swkbd_window.c` and `swkbd_field.h` (the text entry window ShowKeyboard opens) are after TotK Recomp's
`runtime/swkbd_win.c` and `runtime/swkbd_sdl.c` (same repository at `dec303ba`, `LICENSE-MIT`), the copyright line in
`swkbd_window.c`: the owned window whose owner is disabled meanwhile, the timer that polls the controller, inputs that count
once let go, the grid of keys for a controller. Written anew: one window on a thread of its own that draws text and keys
itself, with no EDIT control.

`totk_camera.c` (TotK's direct mouse camera: the mouse after the camera input update's dead zone, clamp and exponent,
the free orbit's final angles and the aiming camera's stick and base loads, for the site table's `totk.cameraInput`,
`totk.cameraActivity`, `totk.orbitBegin`, `totk.orbitAngles`, `totk.orbitState` (its `orbit_state`), `totk.aim*` sites and
the other cameras' (`totk.scope*`, `totk.horse*`, `totk.lockOn*`, `totk.bowLockOn*`, `totk.shield*`, `totk.wakeboard*`,
`totk.tail*`, `totk.climb*`, `totk.waterfall*`, `totk.talk*`: its `camera_load` and `load_sites`), the free camera
(`totk.freeCamera`: its `runtime/freecam.c`, the component pick and the flight), and Ultrahand's held-object
input after its manipulation controller's power curves, `totk.handInput`, with the mouse shake that detaches a fused
part: its `hand_input`, `HAND_PER_COUNT`/`HAND_MAX` and `mouse_shake_step`) is adapted from TotK Recomp's
`runtime/mouse_direct.c`, its patch set `mouse_direct` (github.com/valentderah/totk-pc-recomp; MIT, Copyright (c) 2026
Valiantsin Dzerakh): its rates (0.08 degrees a count, the stick's 70 and 51 degrees a unit, which it takes from Weeping of
the Empire's `engine/runtime/pc_mouse.cpp`), the sample of a camera input step, the free orbit's held pitch and the
stick-and-base pair of loads, rewritten for the Switch 2 build's sites (C callbacks on the context, not a patch page's
veneers) and Longshot's mouse (sensitivity, the Invert mouse rows, the script's motion). The copyright line is kept in
the file's header.
`totk_menu.c` and `totk_menu.h` (the mouse in TotK's own menus) are adapted from TotK Recomp's `runtime/menu_cursor.c` and
the wheel and dialogue clicks of its `runtime/input.c` @ `dec303ba` (github.com/valentderah/totk-pc-recomp; MIT, Copyright
(c) 2026 Valiantsin Dzerakh), the former itself adapted from Weeping of the Empire's
`engine/runtime/totk_menu_cursor.cpp` @ `df0586cd` (github.com/daniel-madrid-07/weeping-of-the-empire; MIT, Copyright (c)
2026 daniel-madrid-07): the focus read, the hit test, the stale hit panes' fallback, the focus writes, the wheel's timing.
Changed: the addresses and offsets read in the Switch 2 main, the code's words and the BoxCursorMgr checked before
anything is written, a list that does not hold together refused, Longshot's window pointer, the input script's pointer,
the middle button. The notice is in the file.
`totk_triggers.c` (a DualSense's triggers for the bow and the shield) takes which action verbs mean what, and the way to
them in the game's memory, from `runtime/totk_trigger.c` and `input_player_verbs` in RenHDrum's `integrations/recomp-c/reference/totk-reference.patch` @ `v0.7.1`
(github.com/trzz1214/RenHDrum), a change for TotK Recomp that RenHDrum's README puts under TotK Recomp's licence (MIT,
Copyright (c) 2026 Valiantsin Dzerakh); the addresses were found in the Switch 2 main, the code is written anew.
`totk_display.c` (TotK's picture at the Output resolution and the screen's shape, the camera's aspect ratio and field
of view with Vert+, the full map's view bounds) follows the method of TotK Recomp's `runtime/resolution.c` and its patch
sets `output`, `scene`, `aspect`, `fov` and `mapview` (github.com/valentderah/totk-pc-recomp; MIT, Copyright (c) 2026
Valiantsin Dzerakh), after MacNativeGames' `games/totk/runtime/game_patches_v143.c` (MIT, Copyright (c) 2026
MacNativeGames contributors); written anew for the Switch 2 build's sites. `totk_layout.c` (the HUD and menu layouts
rewritten for another shape than 16:9) is a C port of TotK Recomp's `tools/ultrawide_layout.py` (MIT, Copyright (c)
2026 Valiantsin Dzerakh; adapted from MacNativeGames' `games/totk/scripts/ultrawide_layout.py`, MIT, Copyright (c) 2026
MacNativeGames contributors): its pane list, distances and checks; the pane names and distances are the values the
community TOTK-Ultrawide mod found (only those values, no code). `prompts_totk.c` (TotK's button prompts) serves what
`builder/crates/build-assets/src/prompts/totk.rs` found by TotK Recomp's `tools/make_romfs_patches.py` and
`tools/button_icons.py` (MIT, Copyright (c) 2026 Valiantsin Dzerakh; the latter adapted from MacNativeGames, MIT,
Copyright (c) 2026 MacNativeGames contributors), written anew. `totk_prompts_live.c` (the prompts changed while the game
runs) follows TotK Recomp's `12eac022` (MIT, Copyright (c) 2026 Valiantsin Dzerakh; there after IamSwan's and dx09271's
pull requests and Weeping of the Empire, MIT): the codes changed at the font engine, the glyph cache's reset, the panes
moved; its sites found again in the Switch 2 build, the code written anew. `totk_heap.c` (the HeapDef's dynamic texture heap grown
with the picture) copies the BYML reader of TotK Recomp's `runtime/resolution.c` (`u32_at`, `key_name`, `field`,
`heap_size_field`) and follows its `res_heap_extra_kib` and `res_heapdef_build` (MIT, Copyright (c) 2026 Valiantsin
Dzerakh, after MacNativeGames' `games/totk/runtime`, MIT, Copyright (c) 2026 MacNativeGames contributors), measured
against the Switch 2 Edition's own 2560x1440 picture. `totk_quality.c` (fix/shadowq: the sun shadow map held at one
size, the cascade range, the grass range, the lightning chances above 60 fps) follows TotK Recomp's patch sets `shadow`,
`cascade`, `grass` and `lightning` (`recomp/patches-v143.txt`) and `runtime/resolution.c` (`shadow_init`,
`res_shadow_range`, `res_grass_range`, `shadow_kib`, `res_grass_heap_extra_kib`; MIT, Copyright (c) 2026 Valiantsin
Dzerakh): their Switch 1 sites found again in the Switch 2 build by their code's shape, the method written anew as
site callbacks and inline rules, the grass heap's growth added to `totk_heap.c`'s HeapDef rewrite; the grass's own reach (fix/view) follows
its 3a44f29b, 254c87a7 and 131d914b, with each kind held to the cells the game loads.
`totk_distance.c` (the scenery's radii in TotK's actor table, fix/view) follows TotK Recomp's `runtime/draw_distance.c`
(00f2d1d4; MIT, Copyright (c) 2026 Valiantsin Dzerakh): its method, kinds of actor and limits.
`totk_dynres.c` (TotK's dynamic resolution held at 100 %) follows
TotK Recomp's patch set `fixres` and `runtime/resolution.c` `res_dynres_live` (MIT, Copyright (c) 2026 Valiantsin
Dzerakh, after MacNativeGames' `patch_fixed_res`, MIT, Copyright (c) 2026 MacNativeGames contributors): the tier's
scale made 1.0 at the controller's epilogue, found again in the Switch 2 build; written anew.
