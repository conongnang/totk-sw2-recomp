# fix/taa2: TotK Recomp's temporal anti-aliasing fixes on TotK's Switch 2 frame

What the branch `fix/taa2` (2026-12-10) found and changed, after `fix/taa` (branch-taa.md): the engine's place before the
particles, the reactive mask, the early depth, and what is left (per-object motion). recomp-audit.md rank 12 (S23, S24,
S25, R036, R037, R038). The PC has an AMD RX 9070 XT: AMD FSR 3.1 is the engine checked. DLSS/DLAA, FSR 4, XeSS and GSR 2
take the same place but were not run here (no NVIDIA GPU, a build without `--upscaler fsr4,xess`); FSR 4 and XeSS take
no reactive mask in Longshot's chain.

## Steps

| Step | TotK Recomp | State |
|---|---|---|
| 1. The engine after the lighting, before the particles | `vk_dlaa.c` `effects_point`, 40c0071, with 7bd579d's composite wait | Done, the default (`RX_VK_TOTK_TAA_POINT`) |
| 2. Reactive mask from the transparents | ad3ecd8's mask (off there: it covered sky and fog) | Done, the default in TotK (`RX_VK_REACTIVE`) |
| 3. The scene depth taken before the transparents | 777def6 | Done (`RX_VK_TOTK_MV_DEPTH`); at the effects point the depth is already that |
| 4. Per-object motion | ad3ecd8, 1d49f64, 9c0dc49, 8dc1fe1 (`vk_mvobj_*`) | Not done (below) |

## TotK's frame after the G-buffer

Read with the new `RX_VK_TOTK_TAA_TRACE=<frame>` (every draw into or from the light target that frame, with its depth,
blend and depth state) and a pass trace, runs `taa2-trace`, `taa2-fx` (frame 2900) and `taa2-fx2` (frame 5000) at Lookout
Landing. After the depth prepass into the light target (`4e6da137d0b7d9bf`, `0fe8924fe687b937`, depth only) and the
G-buffer and decals (6 and 8 targets, about 1,900-3,700 draws, the light target among them):

| Order | Program | Into the light target | Depth |
|---|---|---|---|
| 1 | `2e0a30a50e6f8447..ba57878e05b59317` (12 draws, clears it) | the deferred lighting, blended light volumes | **a depth of its own** (D16, format 124, not the scene's) |
| 2 | `df43944113cd86f1` (2-3 draws) | the sky and fog | the scene's (D32F, 126), test, no write |
| 3 | (a 1280x720 RGBA16F pass, 19 draws, the half-size cloud and fog layer) | - | its own half-size depth |
| 4 | `c5b47348a747cb7a` (1 draw) | the half-size layer's composite | **none** |
| 5 | `90306011afccad39` | reads it: the half-size copy (refraction, next frame's reflections) | none |
| 6 | `64d2638b9957bc92`, `059290c6c1b0792a` (5-7 draws) | the transparents and particles | the scene's, test, **no write** |
| 7 | `34bbf35340e7eb23` | reads it: the bloom's first pass (fix/taa's place) | none |

The shape is TotK Recomp's Switch 1 frame (lighting with a depth of its own, composite without depth, particles with the
scene depth). No draw after the G-buffer writes the scene depth in these frames.

## What changed

- `gpu/vk/totk_taa.h` (plain code, `tests/test_totk_taa.cpp`): `effects_draw` and `EffectsPoint`, the place: the first
  single-target draw into the light target with the scene camera's depth after a single-target draw into it without
  depth (the composite); a multi-target pass after it breaks it. TotK Recomp's safety net: the place is taken only when it
  has held `kSteady` (60) frames in a row; a frame where it does not come runs the engine at the bloom's start and restarts
  the count; a frame whose composite has nothing drawn after it (no particles in view) keeps the count (its engine at the
  bloom's start took the same picture). `Point::Lighting` is the place before the sky and fog (40c0071 alone),
  `Point::Bloom` fix/taa's.
- `vk_temporal.cpp` `temporal_pre_bloom`: takes the draw's depth target (vk_draw.cpp), runs the engine in place before the
  draw at the point (the particles are then drawn over its picture, and unjittered: the camera jitter stops once the engine
  ran in the frame, `totk_jitter_now`); otherwise the bloom's start as before. The status line: `(N before the bloom, N
  before the particles, N with the early depth; point missing N, broken N, with nothing after it N)`; a log line at each
  change between the point and the safety net's fallback.
- Reactive mask (`vk_reactive.cpp`, `vk_draw.cpp` `reactive_scene_draw`, `temporal_totk_reactive_copy`): on by default in
  TotK; the scene's copy is taken only after the point came in the frame and before the engine ran, so the mask is of the
  transparents of a frame whose engine runs at the bloom's start (the warm-up, a frame the point does not fit,
  `=bloom`), never of the sky and fog layers before the composite (TotK Recomp found such a mask covered them), and never
  a copy over the engine's picture (which would have been compared with the next frame's scene, also a fix for
  `RX_VK_REACTIVE=1` with fix/taa's place).
- Early depth (`totk_depth_copy`): where the point came and the engine waits for the bloom's start, the scene depth is
  copied there into an image of the chain's, and the engine reads that copy (`zcopy` in `draw_engine`).
- Switches: `RX_VK_TOTK_TAA_POINT` (kill: `bloom`, `lighting`), `RX_VK_TOTK_MV_DEPTH` (kill), `RX_VK_TOTK_TAA_TRACE` (diag),
  `RX_VK_REACTIVE`'s TotK default.
- With the Upscaler off nothing of this runs: `temporal_pre_bloom` returns before any of it without an engine before the
  bloom (no scene noted), and `reactive_scene_draw` returns before copying (no point noted, no jitter size); the game's
  own picture is drawn by the same commands as before.

## Runs

From the pristine test save, the fast Continue (`-FastUntil 1250`, `HOS_INPUT_SCRIPT=21:A,23.5:A,25.5:A,27.5:A,29.5:A`),
then `50:RRIGHT/3000,56:LUP/3000` (a camera pan, a walk) for the picture runs; window 3120x1440 here (scene 3120x1440),
shots at 2560x1440, kept under `work\shots-<run>\` and `work\cmp2\` (never committed). Runs one at a time: two runs of one
worktree share `work\user` and crashed at the load (`taa2-fx`/`taa2-bloom` first tries, a null read in
ModuleSystemWorker), not this code.

| Run | Switches | What it showed |
|---|---|---|
| `taa2-trace` | `RX_VK_FSR=1`, trace at 3600 | the frame above; the engine runs at `64d2638b9957bc92` every frame once held (`600 before the bloom, 600 of them before the particles`), GPU 7.0 ms |
| `taa2-fx`, `taa2-fx3` | `RX_VK_FSR=1`, the pan and walk | before the "nothing after it" rule: the pan made frames without particles, each restarting the count; the point fell back for 50-150 frames at a time |
| `taa2-fx4`, `taa2-fx5` | the same, with the rule | the point held through the pan and walk: `point missing 0, broken 0`, frames with nothing after the composite 57-63 a 600; once held, every frame before the particles; the early depth used in the warm-up's 60 frames |
| `taa2-bloom` | `RX_VK_TOTK_TAA_POINT=bloom`, `RX_VK_REACTIVE=0`, `RX_VK_TOTK_MV_DEPTH=0` | fix/taa's behaviour for the same frames (`work\cmp2\tl_*.png`: top fix/taa, bottom this branch). Both pictures right; the world's lighting and haze differ between runs (branch-taa: up to 15 levels), so the still pair does not isolate the dust |
| `taa2-rdbg` | `=bloom`, `RX_VK_REACTIVE_DEBUG=1` | the mask in magenta: specks on the dust motes over the square only, nothing on the sky, the haze, the terrain or the roofs (`work\cmp2\rdbg_zoom.png`) |
| `taa2-off` | no engine | no TotK engine line, GPU 6.3-6.6 ms |
| `taa2-t-off`, `-t-bloom`, `-t-fx` | `-Exclusive`, still camera | frame time, below |

**Cost** (renderer's `GPU time ... ms a frame`, the last eight status lines, `-Exclusive`, still camera, 3120x1440):
7.0 ms with no engine (`taa2-t-off`), 8.0-8.1 ms with FSR 3.1 at fix/taa's place (`taa2-t-bloom`), 8.0-8.1 ms at the
effects point with the reactive mask and early depth on (`taa2-t-fx`, every frame before the particles): the move costs
nothing measurable; the engine costs about 1.0-1.1 ms at this size, as in fix/taa. The frame rate read 55-60 fps in both
engine runs (60 without), the same either way.

The last commit (`9ebd53202`: the hook on one line for a test, the early depth counted after the draw, a log line) came
after these builds; its renderer files were syntax-checked with the build's compile commands, not run.

## Which draw gives the scene's depth (issue 20, after 0.5.1)

- `temporal_note_scene_draw` takes the camera and the depth of a frame's first draw that fits. At Lookout Landing that is a
  depth prepass with the light target bound, so all runs above had the right depth. In Hyrule Field, Kakariko and Whistling Hill
  Cave there is none, and the first was the deferred lighting's, whose depth is its own D16 (format 124): FSR then read a wrong
  depth, the effects point never came (`0 before the particles`, `with nothing after it 600`) and it threw its history away
  each frame, so the camera's jitter showed as a shake.
- Now a D16 depth is never the scene's (`totk_taa::scene_depth_format`), and a draw into several targets counts when one of
  them is a light target known from the last frames (`scene_among`, `temporal_totk_scene_among`): the G-buffer's draws, which have
  the scene's camera and depth.
- The picture's shift from frame to frame while standing still (rms, pixels of a 1920-wide shot, across and down):

  | Place | Before | After |
  |---|---|---|
  | Hyrule Field | 0.111 / 0.115 (`fhtr`) | 0.006 / 0.029 (`nfield`) |
  | Kakariko | steps up to about 0.4 in a 13-frame cycle (`fk`) | 0.016 / 0.028 (`nkak`) |
  | Whistling Hill Cave | not measured | 0.025 / 0.042 (`ncave`) |
  | Lookout Landing | steady | about 0.005 (`nlook`) |

  What is left in the first three is the picture's own motion (grass, water, characters) or below what these shots tell apart.
- Walking in Hyrule Field, every frame's FSR ran before the particles (`nwalk`, 600 of 600). **The ghost the report names was
  not seen**, neither with the old code nor the new (`owalk`, `nwalk`, `opan`, `npan`). The wrong depth is the likely
  cause: the old code moved the history by it.

## What is left

1. **Per-object motion (R038, step 4)**: the motion is still the camera's, so characters and animals that move on their own
   leave faint trails. TotK Recomp's way: list the solid scene draws whose position reads an object's own uniform blocks
   (bones, placement), draw them a second time with a vertex shader variant (a translator patch) that computes last
   frame's position from last frame's copies of those blocks (the game double-buffers them; its uniform snapshot keeps
   both), over the camera's motion; its 1d49f64 adds a bias mask from the G-buffer target 0's green (object class: above
   64/255 for characters and held items). Here that needs: the S2 G-buffer c0's class values checked (RGBA8 c0 of the
   6-target pass, `0x10002f18c00` in the trace), the blocks of a skinned draw found in the S2 shaders (NVN bindings), and
   a shader variant through Eden's recompiler. Longshot's `actor_motion` is OoT's vertex layout and stays off for TotK.
2. Not run: DLSS/DLAA (NVIDIA), FSR 4 and XeSS (builds with their runtimes; no mask there), GSR 2.
3. Not seen: fog with dust in a shrine (S23's symptom), ridges at night (S24, `RX_VK_TOTK_TAA_POINT=lighting` against the
   default), a forest canopy for the early depth (R037), the Ultrahand view in a fogged shrine (S25). The test save is at
   Lookout Landing by day.
4. An in-run A/B of the two places (as `RX_VK_TOTK_TAA_DEBUG=alternate` is for the engine) was not made: each place's
   history differs, so frames would not compare.
