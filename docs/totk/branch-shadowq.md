# fix/shadowq: better shadows and TotK Recomp's quality sets on the Switch 2 build

The task: check the sun shadows' size and cascades against TotK Recomp's sets, verify the five-value TEX packing of
fix/shadows on more programs, see whether the depth twin's whole copy costs anything; port TotK Recomp's `shadow`,
`cascade`, `grass` and `lightning` sets where they help, gated on TotK's build, with settings, measured at Lookout
Landing (the test save's Continue).

## What was wrong

1. **The five-value TEX packing was right for the shadow compares and wrong for TotK's other five-value forms.**
   `scripts/totk_tex_forms.py` counts every native TEX form in the build's shader list (27,962 stages). Every list of
   five values in TotK has bit 60 clear: TEX.LL.DC.ARRAY_2D (the sun's compares, 6,315 uses), CUBE_ARRAY.LL (116),
   **ARRAY_2D.LL and 3D.LL with offsets (243)**. fix/shadows' rule kept the coordinates in Ra only for a depth compare
   with a LOD, so the last two read their LOD from the register after the coordinates and their offsets from the LOD.
   The game's own code says which is right: before 198 of those 243 TEX nothing writes the register after the
   coordinates in the 60 instructions before them, while the register after Rb is written before all of them, the same
   as for the shadow compares (the register after y unwritten before 5,972 of 6,315). So bit 60 clear means
   "coordinates in Ra, the rest in Rb", as Eden already had it for TEX.B (0x361). No form with a depth compare, a LOD
   and offsets exists in TotK, so that order inside Rb (LOD, offsets, reference) stays Maxwell's, unseen.
2. **The sun's shadow map changes size every few frames.** The shadow controller (Switch 2 `f_80948d88`, Switch 1 1.4.3
   main+0x68318c, found by the `bfi x, x, #35, #29` that packs its width and height after the `add w, w, #7`) sizes the
   four cascades each frame between a tier's least and largest size by how much of the view they cover. One controller,
   four cascades, asked for 566, 1133, 1024, 512, 2048, 720 and 1440 texels within a minute at Lookout Landing (run sq-diag;
   the cave of the opening's save asks the same and 513). Each size is a new texture and moves the shadow texels, so thin shadows crawl and look blocky near the
   ground (the reason for TotK Recomp's `shadow` set; the Switch 2 Edition does the same as the Switch 1 game).
3. Not wrong, but left by the game as on Switch 1: the cascade distances (20, 40, 80, 160 m, the parameter object's
   immediates at `0x8082e25c..` and, in the field, the controller's own boundaries), the grass map (62.5 m, 256 and 128
   texel maps, the grass heap `草` 9318 KiB as on Switch 1), and the lightning chances per update (0.013333 at
   `0x82e22428`, 0.01 at `0x82e219bc`), so above 60 fps distant bolts and flashes come more often a second.

## What changed

- `gpu/vk/eden/shader_recompiler/frontend/ampere/lower_to_maxwell.h` `general_tex`: five values or more with bit 60
  clear keep their coordinates in Ra (`keeps_a`); with bit 60 set (none in TotK) four in Ra as before. Test:
  `tests/test_lower_tex_ll_dc_array.py` (fails on main for ARRAY_2D.LL and 3D.LL with offsets; also covers the census's
  CUBE_ARRAY.LL, ARRAY_2D.LZ.DC and CUBE.DC forms).
- `host/totk_quality.c` (TotK Recomp's sets `shadow`, `cascade`, `grass`, `lightning`, MIT, its copyright line kept;
  NOTICE.md and host/PROVENANCE.md rows) and twelve sites in TotK's build alone (`game/sites/sites.toml`, after
  `totk.pickReadback`):

  | Site | Switch 2 | Switch 1 1.4.3 | What |
  |---|---|---|---|
  | `totk.shadowSize` | `f_80948d88` +0x480, `before` the `add w14, w14, #7` | main+0x683604 | callback: w14 = the fixed size |
  | `totk.cascadeNear`, `totk.cascadeFar` | `f_80948d88` +0x564 (`ldr s16`), +0x5b8 (s7 before its store) | main+0x6836ec, 0x683740 | `scale_f32` by `totk.cascadeScale` |
  | `totk.grassExtent`, `totk.grassStep`, `totk.grassMap`, `totk.grassCut` | `f_80ab9478` +0x60, +0x70, +0x90, +0xf0 | main+0xa38e58.. | `scale_f32` by `totk.grassScale`; `floor_u32` by `totk.grassMapPx`, `totk.grassCutPx` |
  | `totk.grassHalfExtent`, `totk.grassHalfHalf` | `f_8211d960` +0x54, +0x5c | main+0x2063454.. | `scale_f32` by `totk.grassScale` |
  | `totk.lightningFar`, `totk.lightningNear`, `totk.lightningFlash` | `f_8070d674` +0x6bc, +0x8f0, +0xa44 (the chances' loads) | main+0x62b1fc, 0x62b3d8, 0x62b51c | `scale_f32` by `totk.lightningScale` |

  TotK Recomp's four cascade constructor sites are left out: in the field the controller writes the boundaries itself
  (its issue #606), and the two controller sites scale them where it stores them. The lightning chances' loads
  (realtime2 found the constant but not its loads) are `adrp x8, 0x82e22000` + `ldr s2, [x8, #0x428]` after the same
  random-float shape as on Switch 1 (`bfxil w8, w0, #9, #23`).
- Settings, Graphics > Detail, TotK only (`hideWhen = "!game.totk"`), read at the start, translated in all languages:
  **Shadow resolution** (Game's, 1024, 1536, **2048** the default, 3072; `HOS_TOTK_SHADOW_RES`), **Shadow distance** (50 to
  400 %, 100 the default; `HOS_TOTK_SHADOW_RANGE`), **Grass distance** (100 to 400 %, 100 the default;
  `HOS_TOTK_GRASS_RANGE`). The lightning rule is on by default; `HOS_TOTK_LIGHTNING=0` turns it off. The scale is
  min(vsyncs, 1), 0 (the game's chances) within 5 % of 60 fps or slower, set at each present beside `frame.vsyncs`.
- `host/totk_heap.c`: the HeapDef rewrite grows DynamicTextureAllocatorMem and Graphics for a 3072 map (four layers of
  2 bytes, three in flight, past the game's own largest 2048: 120 MiB) and the grass heap `草` by its size times
  (range / 100)^2 - 1 (TotK Recomp's formula; 9318 -> 37990 KiB at 200 %).
- Tests: `tests/test_totk_quality.py` (the rows, their instructions at their offsets, the values and wiring; the
  callback and helpers compiled: settings made valid, the rules' values, grass sides, the grass heap, the lightning
  scale, nothing in another game or without the sites), `tests/test_totk_heap.py` (the grass heap; its BYML builder now
  counts a key's bytes, for `草`), `tests/test_totk_frame_step.py` (the lightning step at each present).

## Runs

All at Lookout Landing by the fast Continue (`-FastUntil 1250`, `21:A,23.5:A,25.5:A,27.5:A,29.5:A`, `profile-totk`
`-Pristine`), standing still at the Skyview Tower, shots 2560x1440 (`RX_VK_SHOT_W/H`, under `work\shots-<run>`, never
committed), `-Exclusive` (the GPU alone) for every number below, AMD RX 9070 XT, cap 60. GPU time is the renderer's
"GPU time ... a frame" line, the last minute of the run (presents 4,200-6,100), steady to 0.1 ms.

| Run | Build | Setting | GPU time a frame | What |
|---|---|---|---|---|
| sq-r0 | the sites, the old lowering | Shadow resolution Game's | 5.6 ms | 60.0 fps; the game's sizes 512..2048 logged |
| sq-r2048 | the same | 2048 | 6.0 ms (+0.4) | stair and lamp-post shadows on the grass sharper (crops `work\cmp\sq-r0-*.png` against `sq-r2048-*.png`) |
| sq-r3072 | the same | 3072 | 6.4 ms (+0.8) | at 4,500 the sharpest stair stripes and Link's shadow (`cmp\sq-r3072-stairs4500.png` against `sq-r0-stairs4500.png`); at 6,000 a cloud's shadow over the tower (first taken for a fault and the choice removed, c9b18a35f; back in ada3123ba) |
| sq-c200 | the same | 2048, Shadow distance 200 % | 6.0 ms | no cost; at Lookout (all within about 60 m) hardly different |
| sq-g200 | the same | 2048, Grass distance 200 % | 6.0 ms | grass map 125 m, textures 512 and 256, grass heap 9318 -> 37990 KiB; no fatal; no far grass at Lookout |
| sq-diag | diagnostics build, not `-Exclusive` | 2048 | 6.0 ms | one controller (four cascades) asks 512..2048 |
| sq-f0 | the lowering fix | Game's | 5.7 ms | 60.0 fps, no fatal |
| sq-f2048 | the same | 2048 (the default) | 5.9-6.0 ms (+0.3) | as sq-r2048; clouds passing in this run (their shadows move across the yard between 4,500 and 6,000) |
| sq-c50 | the same | 2048, Shadow distance 50 % | 5.9 ms | the far palisade looks to lose the walkway's shadow on it (the last cascade ends at 80 m); clouds |
| sq-hf100 | the same | 2048, the Hyrule Field slot (forest edge, 7:10 PM, cloudy) | 4.8 ms | grass up to the road and the hill |
| sq-hf200 | the same | 2048, Grass distance 200 %, the same slot | 5.0 ms (+0.2) | no fatal; no more grass seen on the far hill at this spot (crops `cmp\sq-hf*-hill.png`) |
| sq-l120 | the same | 2048, `HOS_FPS_MAX=120` | 5.8 ms | 115.7-120.0 fps, speed 1.000; `lightning chances scaled by 0.50 (120 fps)`; at 60 fps (every other run) no scale |
| sq-f3072 | the final build | 3072 | 6.4-6.5 ms (+0.8) | clear weather: at 6,000 Link's shadow and the stair stripes sharp, nothing in shade that should be lit; DynamicTextureAllocatorMem 378880 -> 501760 KiB beside the picture's growth; no fatal |

Weather changes from run to run (the save loads into a clear 2:30 PM; clouds came in sq-r3072, sq-f2048, sq-c50), so
shots are compared at the same present in clear runs; the GPU times hold in either. The Hyrule Field slot is three
DOWNs below the newest in the save list (`21:A,24:DOWN/300,25:DOWN/300,26:DOWN/300,28:A,30:A,32:A` with
`-FastUntil 1250`).

## Checks

`run_all --changed 4974b7ecb` (8 at once): 135 passed, 2 failed, 10 skipped. `test_settings_area_keys` wanted the new rows'
keys held as the graphics area's lines (fixed, 471ee9bfb); `test_no_game_title` fails on main the same (this fork's docs
name the game). Also `cargo test -p sites -p site-table -p game-sites`, `schema-gen --check`, `ffi-gen --check`.

## Ruled out

- **The depth twin's whole copy**: the only texture that gets a twin is the 4 x 4 R32F stand-in (`026cd61b6f4ec08d`'s
  ALWAYS compare); every run here made it once and copied it once (`depth twin of texture #236 ... copied from its
  colour image (1 copies, 0 MB in all)`). Nothing to save.
- **A depth compare with a LOD and offsets**: TotK has none (the census), so the order inside Rb cannot be checked
  against this game.
- **TotK Recomp's `shadow_scale`** (drawing the cascades larger in the renderer, with its shadow filter narrowed by a
  translator patch): with the game's own size held at 2048 the Switch 2 build already draws at TotK Recomp's 2x of its
  960; not ported.

## What is left

- Grass distance and Shadow distance are measured for cost (none and +0.2 ms at 200 %) but showed little at the two
  places tried: their defaults stay the game's (100 %), as TotK Recomp's. A long view over a meadow in clear weather
  (or a frame dump of the grass map's size) would show what Grass distance does.
- The grass cut map: TotK Recomp needed its renderer to write the larger cut map back to the CPU every frame (its issue
  #1653, cut grass reacting to every swing); here cutting grass at 200 % was not tried.
- Lightning: no thunderstorm was reached in a run; the rule is checked by its test and by the scale logged at 120 fps.
- The 243 ARRAY_2D.LL / 3D.LL TEX with offsets: which effect they belong to was not found (their stage keys are in the
  census tool's output); at Lookout the fix changed neither the GPU time (sq-r2048 6.0, sq-f2048 5.9-6.0 ms) nor
  anything seen in the clear shots.
- Shadow resolution 3072 ran a minute at Lookout at +0.8 ms; it is not the default, and a long play at 3072 (memory
  over hours, the Depths, a sky island) was not tried.
