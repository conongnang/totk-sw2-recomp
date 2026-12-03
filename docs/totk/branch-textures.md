# Branch fix/textures: TotK's textures in the Switch 1 GOB, and four NVN procs

Findings, runs and what is left of the texture work (2026-12-03). The merge agent folds the "Now" lines into
[progress.md](progress.md); this page keeps the evidence.

## Result

- **Every file texture draws right** on the title (logo, "Nintendo Switch 2 Edition" banner, menu ornaments, the mural),
  in the opening with no save (stone, stairs, rocks, Link's and Zelda's clothes, the HUD's hearts) and in gameplay from
  the test save (a shrine: floor, walls, shield, HUD icons; the save list's thumbnails and the loading screen's map).
  60 fps in every run, no fatal.
- **The cause**: TotK copies its Switch 1 files' texels into the textures' storage as they are, in the Tegra X1's GOB,
  and Longshot read every block-linear storage in the Switch 2 GOB (offset bits 5 and 6 exchanged).
- **The fix**: TotK runs with every block-linear storage in the Switch 1 GOB. `nvn_texdesc` has a bit `nx_gob`
  (`gpu/render/rx_nvn.h`), set at `nvnTextureInitialize` for every block-linear texture of TotK's
  (`host/totk_textures.c` `totk_texture_made`, gated on `hos_game_is_totk()`). The renderer puts it in the image's key
  (`gpu/vk/vk_texture.cpp` `texture_get`, the cache key's layout and the fast lookup's `tile_h`) and reads or writes such
  a storage in the Switch 1 GOB: the GPU unswizzle and the two ASTC passes (`native_tiling` 0, the shaders' existing
  switch), the CPU unswizzle (`unswizzle_upload`, `texture_tiles::unswizzle`, `texdecode::deswizzle` with `nx`) and the
  write-back swizzle (`texdecode::swizzle` with `nx`). Nothing is converted in guest memory. `HOS_TOTK_NX_GOB`: 0 none
  (as before), 1 only textures made with a packaged layout, 2 every block-linear one (TotK's default).
- **The green jagged lines over the title mural** were effect textures in the wrong GOB: the title's effect draws
  (step 313 of the dump below, five effect programs into the lit 2304x1296 buffer) sample RGBA16F textures of odd sizes
  (330x185, 300x200, 330x224, 300x60, 240x100) that `EffectResLoadingThread` loads with a packaged layout. Read in the
  Switch 2 GOB, each 8x8-texel block's 2-texel pieces were shuffled, which kept the strokes' shapes but cut their edges
  into stairs. Now they are smooth brush strokes that move over the mural, as the title's effect draws them. They stay a
  flat bright green (the textures hold HDR values up to about 9.9, bloom runs after); whether that brightness is the
  console's was not compared (no console picture of the title here).
- **Four NVN procs added** (`host/nvn_native.c`): `nvnCommandBufferReportValue` (a 4-byte `NOP_CLEAR_BUF` of the value),
  `nvnCommandBufferDownsample` (a `NOP_COPY_T2T` of the whole level 0 with the linear filter), `SetColorReductionEnable`
  and `SetColorReductionThresholds` (no-ops). No run logged any of them as missing, but none logged them as missing
  before either: TotK did not call them on the title, in the opening or in the shrine (the first-call lines "the game
  reports a value" and "the game downsamples" never appeared, and no "is not implemented" line).

## What TotK passes

From runs t1 and t2 (`HOS_NVN_LOG_PACKAGED=1`, the title from profile-m1) and t4 (`HOS_NVN_LOG_OBJECTS=1`):

- 459 textures on the title were made with `nvnTextureBuilderSetPackagedTextureLayout`, **none with packaged data**
  (`SetPackagedTextureData` never set): the game writes the texels into the storage itself. Layout bytes
  `[log2 block height, 0, 0, 0, 7, 0, 1, 0]` for every one (block heights 0 to 4; `40 ...` for one 64x64x64 3D texture,
  its block depth), the BNTX's two layout words (`textureLayout`, `textureLayout2` 0x10007). Flags 0x4 (IMAGE) on all.
  Formats: 360 tiny 27x27 ASTC 8x8 sRGB, BC1-BC5 UI textures, a few RGBA8, RGBA16F effect textures.
- At `nvnTextureInitialize` the storage of most of them holds the data already (scored: 40 smoother as Switch 1, 11 as
  Switch 2, 367 either way, 41 empty: data written after Initialize). The "smoother" score (the sum of differences
  between neighbouring 16-byte runs of each 128 bytes) is only a hint: ASTC blocks barely correlate, and for a texture
  whose rows repeat (gradients, narrow bars) reading it in the wrong order halves the sum, so those come out "Switch 2".
  The 11 "Switch 2" ones are such (Gradation128, ScrollBarLine, LogoSwordSh_S; the logo draws right in the Switch 1 GOB).
- Without a packaged layout: 605 textures with flags 0x4 and full mip chains, BC1/BC3/BC4/BC5 and ASTC, 61x61 to
  4096x4096: the world's TexToGo textures, the title's mural among them. Render targets are made every frame with flags
  0x8 (COMPRESSIBLE): 99,491 such makes in a 60 s title run; a handful of linear ones (0x40, 0x14) and the window's
  (0x1).
- So nothing in a texture's description separates Switch 1 data from anything else. With only the packaged-layout
  textures in the Switch 1 GOB (run t3) the logo, banner and menu were right and the mural still blocky; with every one
  (t4) the mural was right too, and nothing that was right before went wrong.
- Offline, every BNTX of the upgrade pack's UI (the three `Nin_Ounce_NVN2` layout archives and the 61
  `UI/Tex/CharaDirectory` pictures, 1,536 textures) has the target `NX  ` and `textureLayout2` 0x10007: built by the Switch
  1 tools. The effect sets (`Effect/*.Nin_Ounce_NVN2.esetb.byml`) hold the VFXB binary only, no textures. No Switch
  2-native texture was found. TotK's sdk names an NvRm surface attribute `ForceTegraRawSwizzling` (among the NvRm colour
  format names), which fits a console that runs this game's surfaces in the X1 swizzle.

## Runs

All 50-120 s, capped, profiles under this worktree's `work\`, shots every 300 presents (game data, under `work\`).

| Run | Build | Profile, input | What it showed |
|---|---|---|---|
| t1 | logging only | profile-m1 | 459 packaged-layout textures, all without packaged data; the title as on main (blocky) |
| t2 | + storage scores | profile-m1 | the scores above |
| t3 | Switch 1 GOB for packaged-layout textures | profile-m1 | logo, banner, menu right; mural blocky; the green strokes smoother but the mural unchanged |
| t4 | `HOS_TOTK_NX_GOB=2` (every block-linear texture) | profile-m1 | the whole title right; 3,360 presents at 60 fps |
| o1 | every texture by default | profile-nosave | the opening right: stone, stairs, hearts, Link and Zelda; 5,640 presents at 60 fps |
| t5, t6 | as o1, `RX_VK_DUMP=1500` | profile-m1 | the title frame step by step (t5's dump folder was outside the sandbox and stayed empty; t6 wrote into the shots folder): the green strokes enter at step 313, the effect draws |
| g1 | + first-call logs for ReportValue and Downsample | profile-totk (pristine), `HOS_INPUT_SCRIPT` A presses | save list, map loading screen, gameplay in a shrine right; 6,840 presents at 60 fps, up to 4,319 draws a frame; no ReportValue, Downsample or missing-proc line |
| g2, g3 | as g1 | profile-totk, DOWN in the save list | DOWN (the d-pad) did not move the list's cursor: the shrine again |

The pristine save was put back and `save-work` removed after the gameplay runs.

## Checks

- `tests/test_texdecode_swizzle.py`: 4,325 Switch 2 layouts as before, plus 768 in the Switch 1 GOB (hand-computed
  offsets, the Switch 2 storage with bytes 32-63 and 64-95 of every 128 exchanged equals the Switch 1 one, round trips,
  `texture_tiles::unswizzle` against `deswizzle` in both orders); PASS with clang++.
- `tests/test_texture_tile_upload.py`: the cut `unswizzle_upload` in both GOBs; PASS with clang++.
- `tests/run_all.py --changed main --jobs 8` (clang++): 124 passed, 0 failed, 4 skipped (the three spirv-val
  fixtures, Linux only, and `test_bc_storage_views`, which needs a Vulkan device in the check). The first pass failed
  `test_astc_upload_chunking` (its stand-in `TexDesc` lacked `nx_gob`), fixed in its own commit. The four C++ checks this
  branch changes (`texdecode_swizzle`, `texture_tile_upload`, `astc_upload_chunking`, `vk_tex_btree_get_fast`) also
  pass with g++.

## Left to do

- **The open world**: the gameplay runs reached a shrine only (the test save's newest slot). The terrain's CPU-filled
  ASTC arrays and the GPU-written textures the CPU reads back (grass maps, pick targets: written back in the Switch 1 GOB
  now) are not seen yet. Choosing an older slot needs a stick press (`LDOWN`?) in `HOS_INPUT_SCRIPT`, or the control
  bridge.
- `mkwvk_texture_decode` (`gpu/vk/texture_decode.cpp`, the mods' BNTX decoder behind `game/crates/api` textures) still
  reads the Switch 2 GOB: a mod reading TotK's BNTX through it gets noise. It takes no description, so it needs a
  `nx` argument (an API change) when TotK mods use it.
- `Downsample` of a multisample source into a smaller target is skipped by `copy_t2t` (a blit cannot read a multisample
  image); TotK has not called Downsample at all so far. `ReportValue` as a ClearBuffer ends the render pass it falls in;
  if it shows up often mid-pass, a counter-style record (written in stream order like `NOP_REPORT_COUNTER`, no pass end)
  is the cheaper form.
- Whether the title's green strokes should be that bright needs a console picture.

## For the merge

- `nvn_texdesc` gained `nx_gob` in the swizzle field's spare bits (no size change); `memcmp` of descriptions now tells
  the two GOBs apart, as intended.
- `gpu/vk/vk_texture.cpp`: `unswizzle_upload` takes a last argument `nx`; the cache key's layout has bit 8 for it, the
  fast lookup's `tile_h` bit 7. A branch touching the same lines merges by hand.
- `texdecode::deswizzle` / `swizzle` and `texture_tiles::unswizzle` take `nx` with a default of `false`: other callers
  are unchanged.
