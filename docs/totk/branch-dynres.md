# Branch fix/dynres: TotK's 3D at the Render resolution past 2560x1440, its dynamic resolution held at 100 %

next-steps.md §1.3 and progress.md's "No anti-aliasing: diagnosed, not fixed". Written 2026-12-07.

## What was wrong

Two things, the first the larger:

1. **The 3D was never drawn above 2560x1440.** TotK's renderer sets its render size once (`f_806db348`, the
   counterpart of 1.4.3's `main+0x585da0`): the picture from the display configuration, and the scene as the
   **smaller of the picture and a scene buffer's size, which is 2560x1440 at any picture** (1.4.3 took the buffer's size
   alone). fix/display's `totk.sceneSize` made the display settings object's scene 3840x2160 at a 4K picture and
   Render resolution 100 %, and its log said so, but every scene pass (the G-buffer's 8 targets, the lighting, the
   forward passes, the tonemap) was 2560x1440 and the FXAA draw scaled that up to the 3840x2160 picture (runs
   dynres-4k-before, dynres-x-off: 213 G-buffer passes of 2560x1440 a frame). These were branch-display's "targets
   still sized 2560x1440 at a 4K picture": not a post chain of its own, the whole scene. The FXAA ran on every frame;
   the picture looked soft and its edges stepped because a 2560x1440 scene was stretched 1.5 times.
2. **The dynamic resolution.** TotK's FXAA is the draw that also scales the scene to the picture (TotK Recomp
   `runtime/vk_dlaa.c`, the comment at `FXAA_FS`); when the dynamic resolution steps below 100 % the game ends the frame
   with a copy shader instead, no FXAA (TotK Recomp `runtime/resolution.c` `res_dynres_live`). In this build the
   controller steps at the boot and during loads (tiers 0.9, 0.8, 0.75, 0.625 logged; up to 19 changes in a run with a
   3840-wide scene) but held 100 % in the world at Lookout Landing in every run, at a 2560 and a 3840 scene, at 60 fps
   and uncapped. So it did not cause the missing anti-aliasing there; it is held now so heavier places and loads keep the
   FXAA and the size.

## The controller in the Switch 2 build

Found by extracting Switch 1 1.4.3's `main` (the ExeFS of the user's own 1.4.3 update, decrypted in memory with the
keys of the PC's emulator, by TotK Recomp's `tools/vendor/macnativegames/extract_exefs.py` run with a small ctypes
stand-in for the `cryptography` module over MSYS2's `libcrypto-3-x64.dll`, then the NSO's LZ4 segments decompressed;
the image stays under `work\s1`, never in git) and disassembling TotK Recomp's
`fixres` site, `main+0x584300`. Its shape is distinctive: a prologue saving d8-d15 and x19-x25 in a 0xb0 frame, a block
of `ldur`/`stur` copies from `x9 = x0 + 0x38`, the frame's 1000.0 cap (`mov w10, #0x447a0000`), a 24-entry ring
(`cmp w11, #0x18; csinc w10, wzr, w10, hi`), a 0.4 threshold (`movk #0x3ecc`), a least-squares fit over the ring, and
the tier lookup by id (+0x134) in a list at +0x150 with 1.0 (`mov w23, #0x3f800000`) when none matches. The ring's
wrap is unique in the Switch 2 main: **`f_806d8580`**, the same function (the same offsets, +0x110 the scene width,
+0x134 the tier id, +0x140..+0x144 its countdown bytes, +0x148 its flags, +0x184/+0x188 the step delays).

| | 1.4.3 | Switch 2 Edition |
|---|---|---|
| The controller | `main+0x584300` | `f_806d8580` (one caller: the graphics manager's frame update `f_806d67a8` at `+0x998`, controller at renderer+0xb40) |
| The epilogue's `mov w9, w23` | `main+0x5848a8` (then `orr x0, x8, x9`, x8 = changed << 33) | `f_806d8580+0x60c` = `0x806d8b8c` (then `orr x0, x8, x9`, x8 = 0x200000000 when the tier held) |
| The cost model | width / 1600, squared; fixed terms 22/12, 33/3, 20, 5 | width / 2048 squared (`* 0.0390625`, squared, `/ 6400`), the budget divided by (width / 2560)^2; fixed terms 8/4, 10, 2.5, a table at `0x82e062e8` |
| The result's use | renderer +0xccc = scale * scene width / output width | renderer +0xe1c = scale * [+0xe14] / [+0xe10] (`0x806d71e4`), copied per view to +0x3c30/+0x3c34 (`0x806d6eac`) |

Why earlier searches missed it: they looked near the scene-size function `f_80d72a28` and for 1600.0; the Switch 2
build's cost model divides by 2560 and 2048 instead, and the controller sits with the renderer at `0x806d....`.

## What changed

- **`totk.sceneLimit`** (`game/sites/sites.toml`, after `totk.dynresScale`): `f_806db348+0xc0`, before `cmp w9, w12`
  (signature from `+0xb0`: `ldp w12, w11, [x11, #0x30]` the buffer's size, ..., `csel w8, w9, w12, lt`, `cmp w10,
  w11`). The callback (`host/totk_dynres.c`, `hos_site_totk_scene_limit`) raises the buffer's size (w12 x w11) to the
  scene host/totk_display.c wants (`hos_totk_scene_now`: the Render resolution's share of the picture) when the buffer is
  smaller; the game then draws the smaller of that and the picture, and makes its targets that size (it flags them for
  re-creation after this function). Logged: `totk: render size: picture 3840x2160, scene buffer 2560x1440 (raised to the
  Render resolution's share), the scene 3840x2160`. Only with TotK's picture made by totk_display.c (`HOS_TOTK_DISPLAY`
  on). **`HOS_TOTK_SCENE_LIMIT=0`** keeps the game's limit.
- **`totk.dynresScale`**: `f_806d8580+0x60c`, after the epilogue's `mov w9, w23`, signature `2a1703e9 a94a4ff4
  aa090100` (`mov w9, w23; ldp x20, x19, [sp, #0xa0]; orr x0, x8, x9`). The callback (`hos_site_totk_dynres`) puts 1.0
  in w9: every tier's scale is 100 %, the method of TotK Recomp's `fixres`. It logs each change of the tier the game
  picked (the first 20, then every 600th). **`HOS_TOTK_FIXRES=0`** gives the game's stepping back.
- Both TotK only (`hos_game_is_totk`; the rows are in TotK's build alone), kill switches in `gpu/vk/switches.def`, rows
  in `builder/crates/sites/tests/site_owners.txt`, provenance in `host/PROVENANCE.md` and `NOTICE.md` (fixres's method).
- Test: `tests/test_totk_dynres.py` (both rows and their signature words, the plumbing, the callbacks against fakes:
  0.9 / 0.8 tiers held at 1.0, the 2560x1440 buffer raised to 3840x2160 or 2880x1620, a smaller wanted scene or a large
  enough buffer left alone, the switches off and another game). `run_all --changed 4974b7ecb`: 82 passed, 0 failed, 9
  skipped (Linux-only); `cargo test -p sites --test repository`: 6 passed.

## The scene-to-picture draw (for fix/taa)

From the pass traces (`RX_VK_PASS_TRACE=1`, `RX_VK_PASS_TRACE_AT=1500`) of runs dynres-before, dynres-4k-before and
dynres-x-on at Lookout Landing (the same programs with this branch's 3840x2160 scene: then every scene pass is 3840x2160); program keys are Longshot's (the `progs` of a pass line), stable across runs of this build:

| Order | Pass | Program | Reads | Writes |
|---|---|---|---|---|
| 1 | the deferred lighting and forward passes, scene size | many (`2e0a30a50e6f8447..ba57878e05b59317`, `df43944113cd86f1`, `c5b47348a747cb7a`, ...) | the G-buffer (8 targets, format 37) | the light target (format 122; the scene size: 2560x1440 before this branch at any picture, 3840x2160 with it at a 4K picture and 100 %) |
| 2 | the tonemap (adds the bloom, the 320x180 chain) | `b54d1315c967e5ca` | the light target, the bloom | a scene-sized target |
| 3 | a copy, scene size | `ab5a27abbe1ac6a4` | that target | a scene-sized target (`T`) |
| 4 | **FXAA, also the scale to the picture** | **`3970ec707e5e4bec`** (1 draw, no depth) | `T` | the picture target (format 122; 3840x2160 at a 4K picture; at a 2560x1440 picture with a 2560x1440 scene it writes the scene target in place) |
| 5 | the HUD and menus | `e62ff877ad6bedf0..` (2, 35, 98 draws) | | the picture target |
| 6 | the window composite (Longshot's) | `92571a803c3187f8` | the picture target | the window texture (3840x2160, format 43) |

So the scene-to-picture draw is the one with program `3970ec707e5e4bec`: a single full-screen draw into the picture-sized
target, sampling a scene-sized one. A temporal upscaler takes the input of pass 4 (`T`, before FXAA) and replaces pass 4.
The copy shader TotK Recomp saw below 100 % (the scale without FXAA) did not run in these runs: the tier was 100 % in
the world (below).

## Runs

All from the pristine test save (fast Continue: `-FastUntil 1250`, `HOS_INPUT_SCRIPT=21:A,23.5:A,25.5:A,27.5:A,29.5:A`),
Lookout Landing, the profile's Render resolution 100 %. 4K: `HOS_WINDOW_SIZE=3840x2160`,
`LONGSHOT_SET=system/graphics:output_res=3840x2160` (the profile's own `output_res` is 2560x1440: a bare `output_res=`
in LONGSHOT_SET does not take). Shots 3840x2160 every 300 presents under `work\shots-<run>\` (not committed). Fps: the
vi lines after 3,000 presents (the world), mean and lowest; "off" is main's behaviour (`HOS_TOTK_SCENE_LIMIT=0
HOS_TOTK_FIXRES=0`).

| Run | Settings | Scene passes (G-buffer) | FXAA pass | Fps in the world | Tier changes |
|---|---|---|---|---|---|
| dynres-before / -after | 2560x1440 picture, fixres off / on (first build) | 2560x1440 | 2560x1440, in place | 58.6 / 58.5 (cap 60, two runs at once) | 4 / 2, all at boot and load |
| dynres-4k-before / -after | 4K, fixres off / on (first build, no sceneLimit) | 2560x1440 | 3840x2160 | 58.8 / 58.8 (two at once) | 2 / 2, load |
| dynres-limtest | 4K, the buffer raised to the picture (experiment) | 3840x2160 (213) | 3840x2160 | 58.8 | 10, boot and load |
| **dynres-x-off** | 4K, off, `-Exclusive` | 2560x1440 (213) | 3840x2160 | 58.8 (lowest 58.5) | 2 |
| **dynres-x-on** | 4K, this branch, `-Exclusive` | **3840x2160 (214)**; no 2560x1440 pass left (bloom chain 1920x1080, 960x540, ...) | 3840x2160 | 58.8 (lowest 58.6) | 13, boot and load, held |
| **dynres-x-on75** | 4K, `HOS_TOTK_SCENE_PCT=75`, `-Exclusive` | 2880x1616 (the scene 2880x1624) | 3840x2160 | 58.8 (lowest 58.4) | 9, held |
| **dynres-u-off** | 4K, off, `HOS_FPS_MAX=240`, `-Exclusive` | 2560x1440 | 3840x2160 | **132.3** (lowest 120.7) | 2 |
| **dynres-u-on** | 4K, this branch, `HOS_FPS_MAX=240`, `-Exclusive` | 3840x2160 | 3840x2160 | **117.7** (lowest 104.2) | 19, boot and load, held |

No FATAL, no fault in any run. The 60 fps cap holds at 4K with the full scene on this PC; uncapped, the 2.25 times the
scene's pixels cost 11 % of the frame rate (132 to 118 fps).

**Edges.** Crops of the same 640x400 (railings, stairs, a lantern) and 480x300 (Link's shield, bow, the grass edge)
regions of frame 8,400 in dynres-x-off and dynres-x-on, at 1:1 and magnified (`work\cmp\x_side.png`,
`x2_side.png`, not committed): off is the 2560x1440 scene stretched 1.5 times, its edges soft and stepped in 1.5-pixel
blocks (the shield's rim, the bow's limbs, the railing's verticals); on draws them at the picture's own pixels with the
game's FXAA over them: thin, smooth edges, the stone and wood texture visibly finer. Both are FXAA'd (the draw
`3970ec707e5e4bec` ran on every traced frame of every run).

## Ruled out

- **The dynamic resolution as the cause of the missing anti-aliasing at Lookout Landing**: the tier was 100 % (`-1`, no
  tier: scale 1.0) in the world in every run, at 60 fps and uncapped, at a 2560 and a 3840 scene; the FXAA draw ran on
  every traced frame. TotK Recomp's "steps down every frame above about 2,970 wide" is 1.2.1's cost model (width /
  1600); the Switch 2 build's divides by 2560 and 2048.
- **The copy shader's frames** (the scale without FXAA below 100 %) were not seen: with the tier at 100 % in the world
  there was none to trace. Its program is not known; the hold makes it unreachable anyway (scale 1.0 at every tier).
- **The scene site (`totk.sceneSize`, the display settings object's +0xb70) alone sizing the 3D**: it does below
  2560x1440 (branch-display's 50 % run) but not above; the renderer's own buffer limit (above) caps it.
- **Finding the buffer's 2560x1440 at its source**: no `mov #2560` near a `#1440`, and the only other packed
  `0x5a0_00000a00`-shaped constant (`0x80b91a28`) is a table of 3072-sized shadow and 1024 / 960 / 800 sizes. The site
  raises the limit where the renderer reads it instead; the targets follow (the game makes them at the size this
  function sets).

## Left

- **Render resolution live**: the renderer calls `f_806db348` at the start (`0x806daf04`) and again when its mode byte
  (+0xe20) changes (`0x806d7a7c`, the frame update); a Render resolution change could set the wanted scene and make
  that call happen again (it flags the targets for re-creation, +0xdf0 |= 9). Not done: the texture heap
  (`host/totk_heap.c`) is sized at the start for the start's scene, so a larger scene later could run out of it; a
  smaller one would be safe. The menu still says the row takes a restart.
- **Supersampling (Render resolution above 100 %)**: the game draws the smaller of the scene and the picture, so a
  share above 100 % is still the picture's size. Raising the picture there too (w9 x w10 at the same site) would let
  the FXAA draw scale down; not tried (the heap and the picture target's other users).
- **The tier `-1`**: the controller's "no tier" (scale 1.0 by its lookup's default). Whether some flag (+0x148 bit 1)
  turns the controller off in the world, or the model fits, was not looked at; the hold covers both.
- **The other scale path**: `0x806d78e4` stores 0.5 or 0.625 * scene / picture at +0xe1c when the manager's +0xdf4
  bits 0x30 are set (another mode: maybe the photo mode or a handheld profile); not held, not seen.
- **Heavier places** (Hyrule Field, the Depths, a sky island, a battle) were not run: the hold is for them.
