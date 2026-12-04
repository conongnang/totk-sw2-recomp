# Next steps

What is left to make TotK's Switch 2 Edition play as well as TotK Recomp plays the Switch 1 game, and what to bring
from TotK Recomp and from Longshot. `progress.md` holds the state and the run recipes; this page holds the plan.
Written 2026-12-03, at M4 (a save loads, the shrine draws at 60 fps), with the play rounds skipped.

**State, 2026-12-04** (progress.md "Now" and Findings): done since: 1.1 (not reproduced; the real-time step makes it
moot), 1.2 (the real-time step, fix/realtime), two of 1.3's fixes (equipment cooldown, trampolines), the open world,
real keyboard and mouse input, the 707 shader programs. At work: the rest of 1.3 and 1.4 (fix/realtime2), movies,
shader preparation, ultrawide and resolution, the mouse camera, RomFS mods and host features, gameplay QA. **Part 3's
DLSS row is wrong**: TotK calls none of NVN's DLSS procs and has no temporal pass to hand over (branch-dlss.md); an
upscaler for TotK needs its own motion vectors and jitter site.

TotK Recomp is MIT: its code may be copied in, keeping its header and adding a row to `NOTICE.md`'s table of files
ported from it. Its 1.4.3 addresses below are Switch 1 addresses: each site has to be found again in the Switch 2
main (build `6fc84352`), whose code is the same engine built by a newer compiler for Armv8.3 (PAC, LSE), so match the
code's shape and its constants, not its bytes. `work\branch-tools\host-dis\dis.sh` disassembles the laid-out image.

## 1. Frame rate and game speed

TotK steps its clock by whole vsyncs: interval / 60 s a frame (TotK Recomp `runtime/frame_rate.c`, the VFR step).
Longshot's real-time pacing showed every frame at 60 fps whatever the game asked, so at interval 2 the game ran at
twice its speed. Since commit `784bf158` (`host/nn_vi.c` `whole_vsync_game`) TotK is shown at its own interval at a 60
Hz base, and the frame rate cap row (Insert menu), `HOS_FPS_MAX` and the movie raise do nothing for TotK.

1. **A steady 60 at the right speed: done, until a hitch** (fix/pacing, `progress.md` Findings). The game's present-interval
   controller (`0x82c3e114`; minimum 1, maximum 2) measured Longshot's pacing sleep in the acquire as frame work and
   held interval 2. For TotK the acquire now returns at once and the wait happens at the game's `nvnSyncWait` on the
   acquire's sync, after the game has timed its frame, as on the console (`host/nvn_native.c` `SYNC_DISPLAY`,
   `host/nn_vi.c` `hos_vi_acquire_on_sync`; `HOS_VI_ACQUIRE_SYNC=0` is the old way). Runs hold interval 1 and 60.0 fps
   from the save load on. TotK Recomp's set `fps60` is not needed: the Switch 2 build's minimum is already 1.
   **Left: after a hitch in play the interval stays at 2** (run `pace2`, 2026-12-03). A load raised it to 2 and it came
   back to 1; a few long frames in the shrine (likely pipeline compiles) raised it again and it stayed at 2, 30 fps, with
   1.5 ms of frame work (the speed stays right). Suspect: the controller's lowering path (`0x82c3e2d0`) asks each
   listener in the list at ctl+0x68 (`ldr x8, [x0, #0x28]!; ldr x8, [x8]; blr x8`, x1 = a record on the stack with the
   candidate, the current interval and a veto byte at sp+0x18, read by `ldrb w8, [sp, #0x18]; cbnz w8, 0x82c3e1dc`),
   and one vetoes in play, perhaps reading the GPU end (+0x138, negative here because the replay's counter timestamps
   run at 0.1x the clock, `gpu/vk/vk_replay.cpp` NOP_REPORT_COUNTER) as a huge value. Find the listener and fix what it
   reads; forcing the controller's maximum (ctl+4) to 1 is the fallback.
2. **Above 60: the real-time step.** TotK Recomp's set `realtime` makes the frame step read a page the host writes each
   present (the 5-frame average of display intervals, at most 1/15 s and at least 1/240 s). Its Switch 2 sites:
   - the frame-step producer, function `0x803783c0`, `fmul s8, s0, s1` at `0x80378468` (s0 = 60.0 / frame+0x2a0 from
     `0x8037842c` and `0x8037845c`, s1 = 0.5 or 1.0 from `0x80378464`; 1.4.3 `main+0x3e5658`);
   - the global ratio, 60 / frame+0x2a0 * 0.5 stored to `0x83b8c438` by `0x82c3dcd8..0x82c3dd00` (1.4.3
     `main+0x2daa54..0x2daa78`), read through GOT `0x83ad53a8` at `0x8080fc0c`, `0x828d0860`, `0x828d11fc`,
     `0x828d1298`, `0x828d1374`;
   - frame+0x88 the interval (written at `0x82c3e21c`), frame+0xe0 60 / interval (`0x82c3e340`).
   Longshot already has the machinery: `hos_frame_seconds_bits` and the inline rules of the sites `frame.seconds`,
   `frame.stepDivide`, `frame.globalStepDivide` (`game/sites/sites.toml`), so the work is TotK's sites in the site
   table under TotK's build, and `whole_vsync_game` returning 0 once they are placed.
3. **The fixes that only matter above 60**, each a TotK Recomp site set to port with the step:
   - the equipment-switch cooldown that never reaches 0 (`realtime`, 1.4.3 `main+0x2b036c`, issue #18);
   - the attack hit list read empty on charged spear hits (`realtime`, `main+0x2906d98`, `main+0x2906dc0`);
   - hair and cloth on their own 30 Hz clock (`cloth`, four sites);
   - trampolines bouncing too high (`bounce`);
   - climbing speed (`climb`);
   - Havok's floor: a step under 1/240 s makes the physics run out of memory or crash (`frame_rate.c` header).
4. Then the Insert menu's frame rate cap and frame generation (DLSS-G, FSR FG) apply to TotK as they do to OoT.

## 2. Open problems

Seen by the user in the play build (`scripts\totk_play.cmd`), 2026-12-03, each with what the logs already say:

- **Zelda's torch in the intro is not drawn at all.** In the opening (run `v-open`, presents 960-1440) 47-56 draws a
  frame are skipped at `gpu/vk/vk_draw.cpp` `SKIP_HERE()` after "a draw without a program": their program failed to
  translate. The logged codes are vertex stages `1:373bb18a7690e65e` (8 of 12), `1:498246159c654380`,
  `1:a38f226c7cb5c7e0`, `1:a78b70c958fa0a97`. These belong to the 707 failing programs below (183 of those are vertex
  stages with native op `0x310`). Fix the translation and the torch and the other dropped draws come back; `RX_VK_DUMP_FAILED=<folder>`
  writes each failing program's native code (`<stage>_<key>.bin`) to start from.
- **Stutter: shaders and pipelines are not all prepared before play.** The builds here use `--no-prepare-shaders`,
  and the log says "Compile shaders: Most (the default): the predicted pipelines are left out; a pipeline no list names
  is made when it is first drawn". Longshot prepares from pipeline-state lists recorded in players' runs, and TotK has
  none (the fork ships no OoT lists either; `fix/gates` made the census read no Switch 1 archive). To do:
  1. build with shader preparation (drop `--no-prepare-shaders`), so TotK's programs are translated at the build;
  2. a program census over TotK's own shader archives in the Switch 2 RomFS, so every program is translated, not only
     those seen;
  3. record TotK's pipeline states while playing and make them a TotK list the build prepares
     (`docs/dev/reference/pipeline-states.md`), and try Compile shaders "All" (`RX_VK_COMPILE_SHADERS=all`, the
     Insert menu's row), which also builds the predicted pipelines;
  4. the 707 programs that fail to translate cost a failed attempt each time they are met.
- **The Insert menu does not stay open: it closes by itself.** The play log shows the menu mod starting
  (`system/menu`) and nothing about it closing. Candidates to check: a Back press it gets from a controller every frame
  (`gpu/vk/ui_draw.h` `MKW_UI_OUT_BACK`: the hosted page did not take Back, so the host closes the menu), the window
  losing focus (`host/display.c`, `WM_APP + 8`), the menu rule that a starting input playback closes it, and anything in
  the menu that reads Ocarina of Time state through a site TotK's build does not place. Try it with keyboard only and
  with no controller plugged in first.

From `progress.md`, "Now", each stands alone:

- **The open world** has not been seen: the test save's newest slot is a shrine. Load an older slot and check the
  terrain's CPU-filled ASTC arrays and the textures the CPU reads back.
- **Real input.** Only scripted input was tried. Check a controller, the keyboard and the mouse in the play build
  (`scripts\totk_play.cmd`): Longshot's hid covers 20 of 50 functions, and the keyboard and mouse states are stubs.
- **Movies** do not play: the VP9 decoder starts but gets no input (`progress.md` step 2).
- **707 shader programs fail to translate** (native ops `0x310`, `0x886`, `0x21a`, `0xa11`, fragment stages without an
  unconditional EXIT; `gpu/vk/eden/shader_recompiler/frontend/ampere/`). None drawn yet; they are materials, caves,
  trees and effects, so expect holes in the open world.
- **Audio effects** other than the light limiter have only run in the unit test.
- **Saves:** `GetSaveDataSize`, `GetSaveDataSizeMax` and `ExtendSaveData` are answered but never reached.
- **Zelda Notes** (`libPorterDll`, loaded with `nn::ro`): `host/totk_porter.c` answers that it is unavailable. The
  voice memories, the drive recorder and the Zelda Notes app link need it, or a host stand-in.
- **WriteTexels** (commit `7d25ae51`): save thumbnails and fused weapons' icons in the Switch 1 GOB, built, not yet seen.
- The smaller items in `progress.md` ("Smaller open items"), and the check on Ocarina of Time that no run here could do.

## 3. From TotK Recomp

| Feature | TotK Recomp | What the Switch 2 port needs |
|---|---|---|
| 60 fps and above, right speed | `runtime/frame_rate.c`; sets `fps60`, `realtime`, `cloth`, `bounce`, `climb` | Part 1 |
| Ultrawide and other screen shapes: camera, HUD at the edges, map and loading screen without bars | sets `aspect` (4 sites), `mapview` (28), `fov` (2); `hud_width`, `vert_plus` | the sites under the Switch 2 build; Longshot's widescreen mod is OoT's alone |
| Mouse camera and aiming, keyboard, remapping, gyro | `runtime/mouse_direct.c` (set `mouse_direct`, 73 sites), `input_map.c`, `motion_fusion.c`, `camera_speed.c` | Longshot's controls and gyro are generic; the mouse camera is TotK's own sites |
| DLSS / DLAA, FSR 3.1 and 4 with the game's motion vectors, frame generation | `runtime/vk_dlaa.c`, `vk_fsr3.cpp`, `vk_fg.cpp`, `vk_mvsurvey.c` | Longshot has the upscalers and frame generation but takes its jitter from OoT's sites; the Switch 2 build calls NVN's own DLSS procs (58 missing in `nvn_native.c`), which hand over the game's inputs: route them to the PC's DLSS or FSR |
| HDR10 with peak, game and HUD brightness | `runtime/vk_hdr.c`, `hdr_*_spv.h` | the Switch 2 build has an HDR path: report HDR supported (`host/nn_vi.c`), add the 10 HDR window metadata procs |
| Custom and fixed resolution, supersampling | `runtime/resolution.c`, set `fixres` | Longshot's dynamic-resolution hooks are OoT's sites (`dynres.*`, `render.fixedScale*`) |
| Quality patches: shadows, cascades, grass, scene, output, steady LOD, fade | sets `shadow`, `cascade`, `grass`, `scene`, `output`, `steady`, `fade` | port the ones the Switch 2 build does not already improve; compare against it first |
| Quick save and load | `runtime/quicksave.c` | host side, save-slot layout as on Switch 1 |
| Play time, Discord presence, amiibo, cheats | `playtime.c`, `discord_rpc.c`, `amiibo.c` / `nfp.c`, `cheats.c` | Longshot has Discord and cheats mods; play time and amiibo are host code to port |
| Emulator mods: RomFS mods, TKMM output, `.ips` / `.pchtxt`, HD texture packs with the texture heap grown, RESTBL | `runtime/mods.c`, `restbl.c`, `tools/switch2_textures.py` (the heap edit) | Longshot has file mods and ExeFS patches; add the RESTBL and texture-heap growth, and check that 1.4.3 RomFS mods apply to the Switch 2 RomFS |
| Freecam, flight, gameplay tweaks, lightning, ability fixes | `freecam.c`, `flight.c`, `gameplay_tweaks.c`; sets `freecam`, `lightning`, `ability` | optional, after the above |
| Fixes for TotK's own bugs other ports fixed | TotK Recomp `docs/maxwell.md` | check each against the Switch 2 renderer |

## 4. From Longshot

Generic, working for TotK already or with little: the Vulkan renderer and its pipeline preparation, the Insert menu,
the Mods tab, file mods, ExeFS patches and cheats, the FPS counter and the performance report, controller support
through SDL (rumble, DualSense, motion), ReShade presets, the CRT and colour-vision filters, Linux and the Steam Deck,
the launcher and updater, input recording and replay, background pause, the thread and memory settings.

Hooked to Ocarina of Time's sites, so each needs TotK's own site under TotK's build (`game/sites/sites.toml`,
`game/mods/*/sites.toml`; the gates of `fix/gates` keep them off TotK now): the real-time step, dynamic and fixed
resolution, the scene buffer format, widescreen and ultrawide, field of view and camera centring, shadows, grass,
the HDR mod's tone curve, the upscalers' jitter, skip-title, text speed (`system/text`), voice language, sprint-walk,
area names, heart containers, damage. Port what TotK has a use for; leave the OoT-only gameplay mods off.

## 5. Order

1. The open world and real input (part 2), as they decide what is playable; the intro's torch and the stutter.
2. The real-time step and its fixes (1.2, 1.3), with the frame rate cap and frame generation (1.4).
3. The 707 shader programs and movies.
4. Upscaling through the game's NVN DLSS calls, HDR, ultrawide, the mouse camera.
5. The rest of parts 3 and 4.
