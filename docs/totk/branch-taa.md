# fix/taa: temporal anti-aliasing for TotK on Longshot's chain

What the branch `fix/taa` (2026-12-07) found and changed so the Upscaling settings do something in TotK, with the runs.
The PC has an AMD RX 9070 XT: AMD FSR 3.1 (built into every build) is the engine checked here. DLSS/DLAA, FSR 4 and XeSS
take the same path but were not run (no NVIDIA GPU, a build without `--upscaler fsr4,xess`).

## Stages

| Stage | State |
|---|---|
| 1. Scene, depth and HUD split found | Done (below, "TotK's frame") |
| 2. Camera-only motion, jitter, temporal AA at the scene's size (FSR 3.1 on AMD) | Done, opt-in: the Upscaler row's AMD FSR 3.1 (or `RX_VK_FSR=1`); the jitter is put into the copies of the camera block the GPU reads |
| 3. Upscaling from a lower render resolution | Written, not run: `RX_VK_TOTK_UPSCALE=1` runs the engine at TotK's scale draw (its FXAA, `3970ec707e5e4bec`) into the picture; off by default, the engine anti-aliases the scene at its size and the FXAA scales it. A run was blocked by the dump reading wrong (below) |
| 4. Moving objects | Not done: camera motion only; the plan is below |

## TotK's frame

Pass trace of frame 3600 at Lookout Landing (run `taa-base`: `RX_VK_PASS_TRACE=1 RX_VK_PASS_TRACE_AT=3600`, the test
save's fast Continue, Render resolution 100 %: scene 2560x1440 for a 2560x1440 picture). In order, for the 2560x1440 targets:

1. **G-buffer**: passes of 6 (and 8) colour targets, RGBA8 (format 37) at c0, with the scene depth (D32F, format 124 on the
   PC, guest `0x10000000000`): about 2,200 draws. The light target, **B10G11R11** (format 122, guest `0x100162ffe00`), is one
   of them (c5 in the frame dump of run `taa-dump-off`).
2. Decals and the deferred lighting into the G-buffer and light target (6c+d, 8c+d passes, ~1,000 draws), half-size
   (1280x720) passes for the lighting and shadows with a half-size depth of their own.
3. Into the light target alone with the scene depth: `2e0a30a50e6f8447` (12 draws), `df43944113cd86f1` (the sky/fog),
   a half-size RGBA16F pass composited back by `c5b47348a747cb7a`, a half-size copy of the light target (`90306011afccad39`,
   1280 wide: what the refraction and next frame's reflections read), then the transparents `64d2638b9957bc92` (6 draws, with
   the scene depth).
4. **The bloom's first pass**: `34bbf35340e7eb23` reads the light target into a 640x360 target (a quarter of its width);
   the bloom chain follows down to 20x11 and back up.
5. The bloom's composite `b54d1315c967e5ca` and the post passes (`ab5a27abbe1ac6a4` out, `3970ec707e5e4bec` back) draw
   **back into the light target**, then **the HUD** (`e62ff877ad6bedf0`, `04ca1f4a004fd93e`, `04d549721c9c169f`: ~125
   draws, no depth) into the same light target, and `92571a803c3187f8` copies it into the 3840x2160 window texture.

The scene camera is the vertex stage's NVN uniform **binding 1** of the scene draws (OoT: binding 0), sead's layout as in
OoT: view-projection at 0x30, projection at 0x70 (w row `0 0 -1 0` at 0xa0), the target's size at 0x120 (run `taa-fsr1`:
`vk: TotK: the scene camera is the vertex stage's uniform binding 1 (2560x1440, format 122, depth 2560x1440 format 124)`;
`the scene's camera: near 0.100, far 1000.5, vertical field of view 45.0 degrees` on the title).

So the place for a temporal pass is after the transparents and before `34bbf35340e7eb23`: the light target's linear light,
with the scene depth whole, and nothing of the bloom, tone map or HUD in it. OoT's "before the bloom" place
(`pre_bloom.h`) learns its place as the first reader after the frame's last draw into the scene; in TotK that last draw is
the HUD's, so TotK's place is found by its shape instead: the first reader of the scene drawing into a target a quarter of
its width or less (`totk_taa.h` `bloom_start`).

## What changed

- `gpu/vk/totk_taa.h` (new, plain code): the build-id gate, the camera block's test (`camera_block`), the engines that run
  before TotK's bloom (`pre_bloom_mode`: every engine of the chain), the bloom's start, and the viewport jitter's arithmetic
  (`jitter_pixels`, `clip_from_pixels`, `jitter_matrix`, `jitter_viewport`).
- `vk_temporal.cpp`: `temporal_totk()` (TotK's build id, `RX_VK_TOTK_TAA=0` off); `pre_bloom_wanted` takes every engine for
  TotK, without OoT's "DLAA before the bloom" row; `temporal_note_scene_draw` reads TotK's camera (binding 1, 0x130 bytes,
  `camera_block`), gives it the viewport's jitter, and takes the scene's size as the picture's (native); `temporal_pre_bloom`
  runs the engine at TotK's bloom start; `temporal_totk_viewport_jitter` (the scene's depth targets of the last frames, an
  engine running, not after it ran this frame); the skinned-draw actor motion (OoT's vertex layout) is not taken for TotK.
- `vk_draw.cpp`: the scene camera from binding 1 for TotK; `uniform_range` gives every copy of the scene camera's block (any
  stage, NVN binding 1, one of the last two blocks the chain took before this frame) the frame's jitter in its view-projection
  and projection, while the engine has not run yet in the frame (the camera jitter, the default); `dynamic_state` moves a
  scene draw's viewport instead with `RX_VK_TOTK_JITTER=viewport` (the first way), with no fast path for it or the draw after
  it; `temporal_pre_bloom` gets the pass's width.
- `vk_fsr3.cpp`, `vk_sgsr2.cpp`: their `hdr()` also answers yes before TotK's bloom (linear light; FSR 3.1's passes are built
  for HDR input already).
- Switches: `RX_VK_TOTK_TAA` (kill), `RX_VK_TOTK_JITTER` (kill: `0` none, `viewport` the first way), `RX_VK_TOTK_TAA_DEBUG=alternate` (diag: the engine draws
  every frame and its picture is written back on even frames only, an A/B within one run).
- Tests: `tests/test_totk_taa.py` (+ `.cpp`); the fixtures of `test_framegen_holds_2d`, `test_rgba16f_scene_default`,
  `test_rgba16f_scene_fsr3` and `test_dlss_pre_bloom` follow.

## Runs

All from the pristine test save, the fast Continue (`-FastUntil 1250`, `HOS_INPUT_SCRIPT=21:A,23.5:A,25.5:A,27.5:A,29.5:A`),
window 2560x1440, scene 2560x1440 (the profile's Render resolution 100 %), shots at 2560x1440 (`RX_VK_SHOT_W/H`) kept
under `work\shots-<run>\` and `work\cmp\` (never committed).

| Run | Switches | What it showed |
|---|---|---|
| `taa-base` | `RX_VK_PASS_TRACE=1`, `_AT=3600` (main's code) | the frame above |
| `taa-fsr2`, `taa-off1` | `RX_VK_FSR=1` / none | FSR 3.1 runs before the bloom every frame: `AMD FSR 3.1 draws before the game's bloom and tone map: 2560x1440, at program 34bbf35340e7eb23`, `fsr3 on the chain: 1800 frames drawn, 2560x1440 -> 2560x1440, jitter -0.438 +0.389 px of 8 phases`. The stairs and awning edges smooth (`work\cmp\stairs.png`), the HUD sharp and unjittered. 60 fps held |
| `taa-alt` | `RX_VK_FSR=1`, `RX_VK_TOTK_TAA_DEBUG=alternate` | in one run, frames 3900..3905 alternate: the engine's picture (edges smooth, `work\cmp\alt_stairs.png`) and the game's jittered scene (stair edges stepped). The mean brightness of the frames stays within 0.2 levels (of 255) between the two (138.5..138.7), so the engine changes no levels; the sharpness figure (mean luma gradient over the stairs) is 12.0 with the engine against 13.0 without |
| `taa-off2`/`-off3`/`-fsr3`/`-fsr-nojit`/`-fsr-chainoff`/`-fsr-nobias` | | ruled out a brightness change from the chain: between runs the world's lighting at frame 3900 differs by up to 15 levels (cloud shadows and time follow the run's real-time pacing, `HOS_TOTK_REALTIME=0` too), in both directions, with and without FSR, and with the chain off; compare shots within one run (`alternate`) |
| `taa-trace67`, `taa-fsr67` | `HOS_TOTK_SCENE_PCT=67`, `RX_VK_FSR=1`, a pass trace / a frame dump | the host logs `scene 1712x968`, but the 3D is still drawn into 2560x1440 targets with 2560x1440 viewports (the dump's `vp 0,1440 2560x-1440`), so the engine ran at 2560x1440 and the picture was right: the scene-size share does not shrink the 3D in this build |
| `taa-fsr4` | `RX_VK_FSR=1`, after the whole-viewport rule | the engine still runs every frame at the bloom's start, 6.8-6.9 ms GPU a frame |
| `taa-cam-alt` | `RX_VK_FSR=1`, `RX_VK_TOTK_TAA_DEBUG=alternate`, the camera jitter | the game's scene moves between the jitter's phases (mean luma difference of the unwritten frames 3901/3903/3905 over the stairs 2.5 levels, against 0.07 with no jitter in `taa-fsr-nojit`) while the engine's picture stays put (0.41 between 3900/3902/3904; the viewport jitter's run `taa-alt`: 0.37); the stairs' edges smooth (`work\cmp\cam_alt.png`); 6.9-7.0 ms GPU a frame |
| `taa-cam-move` | as `taa-move-fsr`, the camera jitter | the pan, the walk and the inventory right (`workpm_move.png`), no fatal, camera cuts only at loads |
| `taa-move-fsr`, `taa-move-off` | `...,50:RRIGHT/3000,56:LUP/3000,62:PLUS,68:PLUS` | a camera pan, a walk, the inventory opened and closed: no ghosting seen at 720p shots, the inventory and the world after it right, no camera-cut storm (cuts only at loads), 60 fps |

**Cost**: the renderer's `GPU time ... ms a frame` at Lookout Landing, 2560x1440, the last eight status lines: 5.7 ms without
(`taa-off2`), 6.9 ms with FSR 3.1 (`taa-fsr2`): **about 1.2 ms a frame**. The frame rate holds 60.

## The dump read wrong (blocked the last builds)

After the merge of main, every build stopped reading the game: `main: segment 0: LZ4: 0 is not a valid match offset`
(builds `build-taa7..9`, and main's own builder on a fresh work folder too). The `main` NSO the builder extracts from
`<dump>.nup` differs from the one main's checkout extracted at 18:50 (`work\build\exefs\main`) in **one byte**, at
offset 11,374,429: `0x60` read as `0x00`, the same in two reads. The file's date is unchanged (2026-12-03). So the bytes
read from F: (the disk or the memory holding its cache) are wrong now, where they were right at 18:50 and 20:41: a hardware
fault for the user to look at (a disk check of F:, a memory test), not code. Until it reads right no game can be built
from the dump. The last commit's renderer files were checked with the build's own compile commands (`-fsyntax-only` of
`vk_temporal.cpp` and `vk_draw.cpp`: clean) and the game-free tests, not in the game.

## What is ruled out

- OoT's learned place (`pre_bloom::learn`): it would run after TotK's HUD (the frame's last draw into the light target is
  the HUD's), on the final picture.
- The game's own TAA: the image has shader option names `fxaa_reprojection` and `filter_aa_reprojection` (gsys), but no
  temporal pass or motion target is drawn (fix/dlss's dump and this trace).
- The brightness differences between runs (above): not the chain, the LOD bias (`RX_VK_UPSCALE_LOD_BIAS=0`) nor the jitter.

## What is left, and where to look

1. **The camera jitter is the renderer's**: the copies of the camera block the GPU reads carry it, the game's memory does not.
   That is what TotK Recomp's site gives (the jitter where 1.4.3 copies the projection, rows 7-10 at +0x70, and the
   view-projection, rows 3-6 at +0x30, into each camera block: `f_70000e31d4`, `runtime/vk_dlaa.c` "jitter in the game's
   camera"), so the full-screen passes and the reflections see the jittered camera too. Not covered: other blocks built from
   the same camera at other addresses (TotK Recomp jittered "the main one and its half-size copy"), and the CPU's use of the
   camera (culling: a sub-pixel, no matter). Water at a low angle was not in view at Lookout Landing; look at a pond with
   `RX_VK_TOTK_TAA_DEBUG=alternate`. A game site (`totk.cameraJitter`; OoT's `jitter.view*` signatures are not in TotK's
   main) would replace both ways.
2. **Upscaling (stage 3)**, after the merge of fix/dynres (main `50e65d18a`): `totk.sceneLimit` lets TotK draw a scene
   smaller or larger than 2560x1440 (the `taa-trace67`/`taa-fsr67` runs above were before it, which is why their scene
   stayed 2560x1440), and fix/dynres names the scale draw: `3970ec707e5e4bec`, TotK's FXAA, one full-screen draw reading a
   scene-sized copy (`T`, written by `ab5a27abbe1ac6a4` after the tone map `b54d1315c967e5ca`) into the picture target
   (format 122), the HUD drawn after it. `totk_scale_draw` (vk_temporal.cpp, behind `RX_VK_TOTK_UPSCALE=1`) takes that draw by
   its shape (`totk_taa.h scale_draw`: one target, not the scene, wider than it), learns the picture's size from it, runs the
   engine there on `T` (linear light 0..1 after the tone map: the chain's linear pair, `prep_lin`/`out_hdr`) into the picture
   target, and leaves the draw out (`temporal_pre_bloom`'s `skip`, vk_draw.cpp `SKIP_HERE`); with the picture known and larger
   than the scene, the bloom's start no longer runs the engine, the jitter lasts until the scale draw, and its sequence is the
   chain's for that scale (`totk_phases`). Not yet run: check at a 4K picture with Auto (3/4: a 2880x1616 scene,
   branch-dynres.md) or `HOS_TOTK_SCENE_PCT=67`, with `RX_VK_FSR=1 RX_VK_TOTK_UPSCALE=1`: the log's `AMD FSR 3.1 draws at the
   game's scale to the picture: 2880x1616 -> 3840x2160`, the HUD sharp, and edges against the FXAA's picture; then make it the
   default. TotK's dynamic resolution (held at 1.0 by fix/dynres) draws into part of its targets; `whole_viewport` leaves such
   frames out.
3. **Moving objects (stage 4)**: the motion is the camera's. TotK Recomp's per-object pass (`runtime/vk_exec_draw.c`
   `vk_mvobj_*`: the draws that read a user bank besides the camera's, drawn again with last frame's banks) is the model; the
   chain's `actor_motion` is OoT's skinned layout and is off for TotK.
4. FSR 3.1 softens the picture a little (the gradient figure above); the Sharpness row does nothing in TotK (it is drawn after OoT's network). The reactive mask
   (`RX_VK_REACTIVE=1`) for particles was not tried in TotK.
5. Not run: DLSS/DLAA (NVIDIA), FSR 4 and XeSS (builds with their runtimes), GSR 2 (the row's value 9: built in, untried).
