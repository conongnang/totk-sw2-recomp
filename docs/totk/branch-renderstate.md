# fix/renderstate: renderer-state gaps from TotK Recomp (recomp-audit ranks 5-7, 13, 14, 18)

Branch `fix/renderstate`, from `fix/batch2` (which added the `RX_VK_CENSUS=1` diagnostic). Not merged.

## What was done

| Rank | Rows | Result |
|---:|---|---|
| 5 | M060, M105 | Not reached: no draw blends with an SRC1 factor in any census run. Left as is |
| 6 | M061 | Not reached: no draw with an alpha function other than ALWAYS. Left as is |
| 7 | R004 | Ported: a depth texture read as data gets a nearest form of its sampler |
| 13 | M057, M058, M107 | Line width ported; point size recorded and censused, reached by one program, not ported (below) |
| 14 | M062, M066 | Not reached: no logic op other than COPY, no destination-alpha factor on an RGBX / BGRX target. Left as is |
| 18 | R005 | Not needed so far: no stripe or acne seen |

### The census (`RX_VK_CENSUS=1`, extended)

`gpu/vk/vk_draw.cpp` `census_draw` now also tells: lines drawn (topology or polygon mode LINE, with the state's width),
points drawn (whether the program's pre-raster stages write the point size, and the state's size; a draw at a state size
other than 1 with no size written is its own kind, "points drawn at the state's size"), logic ops other than COPY, and
DST_ALPHA / ONE_MINUS_DST_ALPHA / SRC_ALPHA_SATURATE on an X-format target. The depth-as-data line names the sampler's
reduction and the texture's format and levels. `host/nvn_native.c` logs each distinct SetLineWidth / SetPointSize value
(8 at most) with the count of calls at powers of two.

Census runs (pristine `profile-totk`, `-FastUntil 1250`, the script `work\census-script.txt`: walk, camera, bow (ZR),
Ultrahand (L + right stick), PLUS menu with R pages, MINUS map, more walking and bow; 200 s each, the third and fourth after
the shaders were prepared):

- Dual-source factors, alpha test, logic ops, DST_ALPHA on X targets: 0 draws (rs-census3, rs-census4; fix/batch2's c1 too).
- Depth as data through a linear filter: 5-6 programs, all samplers min LINEAR_MIPMAP_LINEAR (5), mag LINEAR, no
  reduction, textures of one level: `c52f4ba1fdbbc83c` (320x180 and 160x90 depth reductions, sampler 259),
  `7e101c436e0af897` (192x192, sampler 357/358), `ac8687f501fe6eb2` (the full 2560x1440 depth, 350/351),
  `2f8eef3e32e2fd43` and `fc3a7c3dbc7e3de0` (the full depth, 259 and 603). Formats 124 and 126.
- Lines: one program, `2439b9d108d9a910`, a line strip into a 144x144 target, a few draws, at widths 4.5 and 2.25 (the
  only values other than 1 the game passes to SetLineWidth in these runs).
- Points: 11 programs. Six write the point size (256x256 / 512x512 targets). Five write none: four drew only while the
  state's size was 1 (1x1 targets, 256x144, 80x36, the 2560x1440 two-target `713432e014cd6063`); one,
  **`cfefe632712e28b2`, draws its points (65536+ in 200 s) into a half-size three-target buffer (1280x720 / 1560x720)
  while the state's size is 5**: on the console 5x5 points, here 1 px.

## Rank 7: depth read as data through a linear sampler

TotK Recomp 6029719 (after MacNativeGames 6283599): "the game binds linear samplers to depth it reads as data", and the
console reads one texel there. That claim was not checked against hardware here (no capture of the console; TotK Recomp's
`docs/maxwell.md` has no note on it beyond 2.12's compare / reduction). What supports it: the game binds LINEAR_MIPMAP_LINEAR
samplers to single-level depth textures, which only makes sense if the filter does not apply; and filtered depth at an
edge is a depth no surface has.

The port (`gpu/vk/vk_draw.cpp`): both texture bind sites pass `depth_img && !d.is_depth` to `sampler_for`, which hands it
to `sampler_make` past its thread table; `sampler_make` keys the point form apart (`0xD7`) and makes it nearest (mag, min,
mip) with no anisotropy. The rule is `gpu/vk/state_rules.h` `depth_data_nearest`: a depth (or stencil) image, no compare,
no min / max reduction (a reduction's footprint is its point), switch not set. Stencil views get it too, as Vulkan allows
no linear filter on them anyway. A compare keeps its linear filter (PCF, as before).

Switches: `RX_VK_DEPTH_DATA_LINEAR=1` keeps the game's filter. `RX_VK_DEPTH_DATA_AB=<n>` (`gpu/vk/vk_replay.cpp`) turns
between the two every n presents (nearest first, turning at n/2 past each multiple of n, `samplers_changed()` at each
turn), so with `RX_VK_SHOT_EVERY=<n>` the screenshots alternate nearest, linear, ... of one still pose.

The A/B (rs-ab4k: still camera at Lookout Landing after Continue, `RX_VK_DEPTH_DATA_AB=60`, `RX_VK_SHOT_EVERY=60`,
3840x2160 shots): the mean frame difference over 26 pairs at shot offsets 1, 2, 3, 4 (odd: nearest against linear; even:
the same side) was 1.66, 2.13, 2.17, 2.20 (of 255): the odd offsets sit on the even ones' line, so whatever the filter
changes is below the frame-to-frame motion (swaying trees, Link's idle, clouds). Crops of the tree line against the sky
show the same edge differences in nearest-nearest pairs as in nearest-linear ones. Likely why: the full-size passes read
the depth at pixel centres, where a linear filter returns the texel itself; only reads off the centres (the reductions
scaled up) can differ. An earlier pair of separate runs (rs-on2 / rs-off2) is no A/B: the game's clock and weather
differ between runs (one turned overcast at 3 PM).

## Rank 13: line width and point size

`SetLineWidth` / `SetPointSize` are recorded (`NOP_RASTER_SIZE`, `nvn_p_raster_size` in `gpu/render/rx_nvn.h`; the
replay keeps them in `NvnState::line_width` / `point_size`; the mesh batch scan passes the op). A draw of lines
(`state_rules::draws_lines`) sets `vkCmdSetLineWidth` to the game's width within `lineWidthRange` where the device has
`wideLines` (all queried features are enabled at device creation; the RX 9070: wide lines, 1..8191.88), and only when it
differs from what the command buffer has (`CmdBound::line_w`, reset to 1 with the dynamic state). The log of rs-census4:
"lines drawn 4.5 pixels wide", "2.25 pixels wide". `RX_VK_LINE_WIDTH_ONE=1`: one pixel as before.

Point size, not ported: the size must reach the shader (Vulkan has no point size state), so a program whose stages write
none needs a variant per state size (Eden's `RuntimeInfo::fixed_state_point_size`, set in `vk_shader.cpp` to 1 today).
The program variants are keyed on texture answers only (`vk_shader.h` `Program::Answer`, the pipeline state list's
questions), and `vk_shader.cpp`'s bytes are part of the translator's stamp, so this is a change of the variant key and the
program cache, not a draw-time state. Only `cfefe632712e28b2` is affected in what the census saw.

## Rank 18: D16 compare reference

Not ported. The shots of all runs here (sun shadows on the ground, the walls, Link) show no stripes or acne; branch-shadows
found the fork's shadows right too. Port only if a stripe is seen (patch 0009 of TotK Recomp: round Dref to 1/65535 for
D16 array compares).

## Tests

`tests/test_state_rules.py` (`tests/state_rules_test.cpp`): `depth_data_nearest` (depth without compare nearest; compare,
reduction, colour, the switch keep the filter), `draws_lines` and `line_width` (game width within the range with wide
lines; 1 without, for 0 or negative widths; clamped at both ends), and the source checks: both bind sites pass the flag,
the point form's key, the line draw's width, the replay's and the host's recording. Fails on fix/batch2 (no header, no
needles). `python -I tests/test_state_rules.py --cxx <worktree>\tools\llvm-mingw\bin\clang++.exe`.

## Runs

| Run | What | Result |
|---|---|---|
| rs-census, rs-on | first runs | spent in the first start's shader preparation (built with `-NoPrepare`) |
| rs-census2 | census, 240 s | world reached at the end; points, depth reads; SetPointSize 5 seen |
| rs-on2 / rs-off2 | separate runs, still camera | no A/B: game clock and weather differ |
| rs-ab | `RX_VK_DEPTH_DATA_AB=60`, 1280x720 shots | turns every 60 presents as meant; differences dominated by motion |
| rs-ab4k | the same, 3840x2160 shots | no difference above noise (above) |
| rs-census3 | census, 200 s | no SRC1, alpha test, logic op, X-target DST_ALPHA; line widths 4.5, 2.25 |
| rs-census4 | census with the recorded sizes | lines drawn 4.5 / 2.25 wide; `cfefe632712e28b2` points at size 5 |

## What is left

- Point size for `cfefe632712e28b2` (and any program writing none): a program-variant answer for the state's point size
  and Eden's `fixed_state_point_size`. First a look at what that program draws (its 3 targets at half size), to judge
  whether 5x5 points change the picture.
- What the 144x144 line strip is (a look at the target with `RX_VK_WATCH_PROG=2439b9d108d9a910`), to see the width matters.
- A hand check of rank 7 where TotK Recomp saw it (shadow-mask halos at object edges, positions in mid-air), with
  `RX_VK_DEPTH_DATA_AB`.
