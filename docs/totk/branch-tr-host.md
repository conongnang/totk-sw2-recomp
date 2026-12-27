# fix/tr-host: TotK Recomp's fixes outside the renderer since dec303ba (2026-12-27)

TotK Recomp `dec303ba..dfe9f1b6` (origin/dev, 92 commits without merges). Nothing here was seen in the game: no run was made,
and the whole game was not built.

## Taken

**1. The threads a frame waits on keep to the fast cores of a hybrid CPU.** Not in the range: TotK Recomp has had it since
3a26046c (2026-11-08) and no page here named it. Found while looking for what this PC's frame drops could come from (an
i7-13700: 8 P-cores, logical processors 0-15; 8 E-cores, 16-23). This fork kept one P-core for the render thread and gave every
other thread the remaining 22 logical processors, E-cores included, so Windows could run the game's main thread on an E-core, at
about 60 % of the speed. Now the main thread, the Presentation Thread and the recorder thread have the other 7 P-cores
(`gpu/vk/frame_cpus.h`, `game_cpus` in `host/hos_thread.c`, the recorder's start hook in `vk_replay.cpp`). TotK Recomp's threads
select CPU sets; the game's threads here already have an affinity mask, which Windows takes first, so the mask is made smaller.
Nothing changes on a CPU of one kind, with fewer than 4 P-cores, or with no core reserved. Switch: `HOS_PCORE=0`, as before.
**That this is the cause of the drops is a guess**: how often those threads were on an E-core was not measured. An older note at
`HOS_PIN` has the main thread and the ModuleSystem workers slower on a core of their own each than where Windows put them; this
gives three threads 7 cores together, which is another thing, but it is a reason to measure.

**2. A save's old work copy that cannot be deleted no longer costs the game its save** (8adbbbfe's save part; `host/nn_fs.c`
`save_mount`). Another program holding a file in `save-work` made the mount fail; now this run's copy is made beside it. No
switch: it acts only after the failure.

**3. A rock or wall with every piece broken no longer crashes the world near it** (958defb9; site `totk.brokenVariant`,
`f_809a6bbc+0x94`). The game reads the type of a model variant it has already set to null; the read is stepped over. Under
`HOS_TOTK_GUARDS=0` with the other guards.

**4. A zstd decode whose length no buffer has goes to the game's decoder** (9a61f1f1; `host/hos_zstd.c` `hos_zstd_frames`). A
length near 2^64 passed the overlap check by wrapping. No switch.

**5. The game thread that waits for the renderer at the start lets its core's other threads run.** Not from TotK Recomp: this
PC's own log has the Presentation Thread holding core 1 for 2.1 s at the start, and eight threads that stood still and then ran
without a core. `hos_renderer_wait` gives the virtual core up while it waits (`host/display.c`, `host/posix/display_sdl.c`).
Switch: `HOS_RENDERER_WAIT_AWAY=0`, as before.

## What this PC's logs say about the frame drops

Read from the logs of earlier runs (RX 6800, 3840x2160 shown in 2560x1440): correlations, no measurement.

- In play the virtual cores are not it: waits of 25-60 us on average, the longest mostly 2-4 ms, none given up on. So
  loop_checkpoint, the first suspect, would not help either: the lifter here already polls at every loop's back edge.
- Bursts of 19-23 frames of 22-30 ms within 5 s fall together with a 2048 x 2048 x 4 depth texture (NVN 0x32, 32 MB, by its size
  the sun's shadow map) "finalized by the game" again and again and uploaded anew, 4.5-4.7 MB a frame unswizzled on the CPU
  ("slow submit: 15.6 ms ... uploads 7.5"). 40 such lines. This is the renderer's, and worth a look there.
- 57 "slow submit" lines, two of 684 and 329 ms.
- The E-cores (1. above).

## Every commit of the range

| Commit | What | Here |
|---|---|---|
| 83c3864f, e102661a, cf4f4f1f | loop_checkpoint: long loops give the core back | already here: every loop's back edge polls (`polls_on_cycles`) |
| e77172da | the checkpoint returns 1 only when it yielded | not for this fork: `hos_vcore_checkpoint` returns nothing |
| 958defb9 | null model variant | taken (3) |
| 8adbbbfe | texture, mirror, save, memset, iGPU defaults | save part taken (2); memset already here (`HOS_GUEST_LIBC`); the rest is the renderer's |
| 9a61f1f1 | zstd spans | taken (4) |
| d3ae091d | only a slot folder named as the save's | already here: `save_slot_of` wants `slot_` |
| c953084e | cheats of a disabled mod stay off | already here: `hos_cheat_on` starts at 0, set only for mods that are on |
| 1aed00fa | stale core-wait target in thr_free | not for this fork: the cores hold no such pointer, and an ended thread has given its core up |
| 37eaa60f | the pad paused behind other programs | already here: the row "Controller in background", `HOS_INPUT_BACKGROUND`. A button still held as the window comes back counts at once here; not ported |
| d3178822 | motion sensor tried again | already here: `motion_poll`, every 2 s |
| fd3e56bb | a test's build note | not for this fork |
| b4a4340e | pending commits over a chosen test save | already here: `totk_run.ps1 -Pristine` deletes `save-work`, journals with it |
| 0e763cc1 | DLSS models M and L | already here: the row has K, M, L; `RX_VK_DLSS_PRESET` |
| 2abead67, 1ae87ab1, f3093c30 | live prompts' races | already here another way: each icon has its own code in the glyph cache, the state is under a lock, and a change clears no cache |
| 88ed41ce, e364ef30, aa905323, 2c07c09c, 1c2728fe | startup monitor | left out: fullscreen starts on the saved monitor; a window starts at 1280 x 720 where Windows puts it |
| da8be000, df44eb64 | grass fade-in | left out: **needs the renderer** (below) |
| a67ec84e | GameDataList hash check | not for this fork: a tool for makers of merged Switch 1 mods, reads that port's own layout |
| e7a0f05d | vertical mouse steps in quick lists | left out: off by default there, for one Switch 1 mod; the wheel steps the strips here |
| 66951397 | UI races, gyro reset keys, idle pad handoff | not for this fork: its own menu, and one pad at a time; here all pads are read together |
| 1b36554a | IPC header sizes | not for this fork: no IPC parser; `hos_svc.c` answers a fixed success |
| 90af360e, 036d27a1, c4821aa3 | diagnostics, SDL audio lock, cheat toggles | not for this fork: its own code (cheats here are Rust) |
| 33ceecc4, 63521114, 5b2b06cc, c0449444 | crash dialog and report | not for this fork: the builder's crash record and window |
| 31bd9850, 5dd388bb, d247d779, 5635790d, 570b5085 | menu, configurator, mod installer | not for this fork: its own |
| 5946fbdb, cf55e13a, dfbe2e61 | input scripts and recordings | not for this fork: `input_movie.c` keeps every read |
| fd87fd85 | two scripted runs with one profile | left out: a run's save is held by a lock here; `totk_run.ps1` was not checked for this case |
| a9aeabf9 | the picture's rectangle as one snapshot | not for this fork: its own code |
| 00220a41 | game version 1.1.1 | not for this fork |
| 082ceef3, 988b9a66, fbe32ddf, daf3ebb2, f716bad2, a02d5acb, a548af36, bc7000e5, a0f2e97e, 2f9066be, 3854df2b, a8ac0860 | its CI and tests | not for this fork |
| 69c480cb, 84173a11, e08a8c67, b38a2748 | Linux | not for this fork |
| ecda2956, ca308be0, a83eef02, db1134c6, 0ab823b6, 5bae9efb | versions, its launcher, looks, texts | not for this fork |
| 31686b7e, 07d82721, 811b8e16, fac0c8e9, 4c17bce5, 8c11c7c2, 1ec647ff, d19c22a3, 34ad0c3b, 4ceabc25, 8b831ddb, 6fbdb78a, be393d21, a03c408a, e93832c1, 07632993, 07058f9e, 38dc4962, 1ecbe0e5, 90e7f3a8, 134cd367, a1314f4e, 1e63b98f | Vulkan, upscalers, ReShade | the renderer's: not looked at here |

### Grass fade-in, for whoever takes the renderer's part

The game code's part draws a cell's plants from further out (the float at `[model + 0x10] + 0x1a0` scaled); alone it only moves
the pop-in. The fade itself is a word in the draw's base instance and a shader patch that dithers the plants
(`spirv_grass_fade`). The eight loads (`ldr sN, [x, #0x1a0]`) in the Switch 2 build, matched by the instruction and by the grass
classes `sites.toml` already names, not compared further: blades `f_80ec3b20+0x440`, `+0x5e0`; long flowers `f_80ebc1a0+0x47c`,
`+0xb28`; flowers `f_80ebe880+0x444`; petals `f_80ec0f40+0x448`; turf `f_80ec7540+0x580`; stones `f_81fb2870+0x310`.

## Checked

No test starts the game. "Fails without" is the test run on the code before the fix.

- 1: `test_reserved_core_mask` runs the real placement over made-up CPUs (an i7-13700, an i5-1235U, one kind of core, a
  7950X3D, the process kept to some cores, the switch off) and must fail with the rule taken out or given to every thread: it
  does. `test_reserved_core` (with clang), `test_rt_pin`, `test_recorder_sync` pass. `hos_thread.c` and `vk_replay.cpp` go
  through the compiler with the build's own flags (syntax only).
- 2: `test_save_safety_windows` (new case mount-work-stuck, fails without), `test_fs_save_commit`.
- 3: `test_totk_guards` (new case; not shown failing without, as the site did not exist), `cargo test -p sites`; the rule's
  signature and guards match the image.
- 4: `test_native_zstd` with Python 3.14 (fails without).
- 5: `test_windows_display_startup` (fails without).
- `test_switch_table`: 845 switches, the two new ones in it. `test_doc_anchors`, `test_doc_commands`.

## Not checked

- Anything in the game; the whole build; `host/posix/display_sdl.c` was not compiled (Linux).
- Whether 1 changes the frame time at all, for better or worse.
- 3 was matched to the image (signature and guards), not seen to stop a crash.

## What a run should look for

- **1**: the log's lines "threads: sead::MainThread on the CPU's fast cores, logical processors 0x3fff", the same for the
  Presentation Thread, and "vk: the recorder thread on the CPU's fast cores". Then the same place with `HOS_PCORE=0`, both with
  `-Exclusive`: average, 1 % low, p99. The threads are placed once, so `HOS_AB` cannot alternate it: two runs. If it is slower,
  turn the default round in `game_cpus` and the recorder's hook.
- **5**: no "ran without a core after 2000 ms" lines at the start. The order things happen in at the start is new, so look at
  the first scene's ground and light once.
- **3**: near New Serenne Stable or any broken rock, "destructible actor with no model variant on, its type not read" instead of a crash.
- Continue, save, and start again: the save is there.
