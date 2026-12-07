# Branch fix/display: TotK's screen shapes and resolution

next-steps.md part 3's "Ultrawide and other screen shapes" and "Custom and fixed resolution" rows. What this branch
changed, each site, the runs and what they showed, what is left. Written 2026-12-04.

## What changed

TotK's Switch 2 Edition composes a 2560x1440 picture (its canvas: the UI's 1920x1080 grid is mapped onto it) at the top
left of a 3840x2160 window texture, and sets the window's crop to it; its 3D is drawn at up to 1920x1080 (3/4 of the
picture) and upscaled by the game. fix/gates H9 showed that picture whole, in bars, on any other shape. Now:

- **The picture follows the Output resolution and the screen's shape** (`host/totk_display.c`). The picture is the Output
  resolution (`hos_output_size`), widened or narrowed to the screen's shape the way Longshot's widescreen picture is
  (`host/hos_wide_size.h`: an Output resolution of a shape of its own, the Aspect ratio row's monitor shape, `HOS_ASPECT`;
  at most 5120x2160's pixels when widened). The game is given it at three sites (below): its canvas, its 3D size, and a
  window large enough for it. The window's crop and the present follow by themselves (`nvn: window crop 0,0 3440x1440`).
- **The camera** takes the picture's ratio in place of 16:9 (Hor+: a wider screen shows more at the sides, the vertical
  view kept), at the camera update, the camera setup and two viewport routines; only a ratio of 16:9 (within 1 %) is
  replaced, so a square capture keeps its own.
- **The field of view**: the camera's vertical angle times the Field of view slider (`system/fov`'s `field_of_view`, read
  by name every half second: that mod's camera service drives Ocarina of Time's camera, not TotK's) or
  `HOS_TOTK_FOV=<percent>`. On a picture narrower than 16:9, **Vert+** (on by default, `HOS_TOTK_VERT_PLUS=0` for Hor-):
  the factor that keeps the 16:9 width, `2 atan(tan(v/2) * (16/9) / aspect) / v` with v = 51.2 degrees (TotK Recomp's
  measurement of the game's vertical angle). The decision to default it on (TotK Recomp defaults it off) is this
  branch's: a 16:10 Steam Deck or laptop then sees the 16:9 width and more above and below.
- **The HUD and the menus** (`host/totk_layout.c`): when the game opens `UI/LayoutArchive/Common.Product.140.Nin_Ounce_NVN2.blarc.zs`,
  `host/nn_fs.c` OpenFile reads instead a copy rewritten for the picture's shape (`hos_ultrawide_redirect`, the hook that
  was a stub), written once a run to the game folder's `cache/totk-layout/<w>x<h>/` as a zstd frame of raw blocks
  (`hos_zs_write`). Every layout's root pane is scaled back to 16:9 on the stretched axis, full-screen backgrounds
  stretched back, the HUD moved out to the screen's corners (wider) or top and bottom (narrower), the full map and the
  loading screen's map as wide as the screen, the world markers (lock-on, enemy life, speech balloons, the ability
  reticle) kept on their targets. This is TotK Recomp's `tools/ultrawide_layout.py` ported to C, with its checks: each
  pane by name, each field and animation key holding the 16:9 value before it is written, else left and counted. On the
  Switch 2 archive all 475 edits apply, none is left (the Switch 2 Edition's layouts are 1.4.3's). Edits are in place,
  so the resource size table holds. `HOS_TOTK_LAYOUT=0` serves the game's own; `HOS_TOTK_HUD_WIDTH=21:9` or `16:9` keeps
  the HUD in that middle area of a wider picture (the menus' frames and backgrounds still fill the screen).
- **The full map's names and icons** over the whole screen: its seven view tests bound a group's records to +-960 x
  +-540 of the map's centre (the 1920x1080 layout's half size); they take the screen's half size in the layout's units.
- **The 3D's size**: the Render resolution row's share of the picture (read at the start: 100 %, 92 %, ... 33 %), or at
  Auto the game's own 3/4 of the picture, which the game's dynamic resolution steps down from. `HOS_TOTK_SCENE_PCT=<25..200>`
  overrides it (above 100 the game draws a larger scene and scales it down: supersampling). A larger picture than the
  screen (a 4K Output resolution on a 1080p screen) is the other way to supersample: the present scales it down.
- `HOS_TOTK_DISPLAY=0` puts back the game's own 2560x1440 picture and camera.

The sites are their own block in `game/sites/sites.toml` ("fix/display", before the named locations), 37 rows, each with a
C callback in `host/totk_display.c` (`engine = "hos_site_totk_*"`, plumbed through `host/game_host.h`,
`game/crates/host-sys/src/{ffi.rs,sites.rs}` and `game/crates/game-core/src/engine.rs`).

## The sites

Addresses are the Switch 2 main (build `6fc84352`) as the builder lays it out; the Switch 1 1.4.3 counterparts are
TotK Recomp's `recomp/patches-v143.txt`.

| Site | Switch 2 | What the callback does | Switch 1 1.4.3 |
|---|---|---|---|
| `totk.canvasSize` | `f_80d72a28+0x1114`, after `movk x9, #0x5a0, lsl #32` (stored at +0xb68) | x9 = the picture | set `output`, `main+0x3dcb28` (the display configuration's canvas) |
| `totk.sceneSize` | `f_80d72a28+0x1104`, after `movk x11, #0x438, lsl #32` (stored at +0xb70) | x11 = the scene (3/4 of the picture, or the Render resolution's share) | set `scene`, `main+0x585e48` (the renderer's +0xcc4/+0xcc8) |
| `totk.windowSize` | `f_80c2b0e0+0x150`, after `movk x8, #0x870, lsl #32` (nnMain's create argument +0x14) | x8 = at least 3840x2160, at least the picture | set `output`, `main+0xbdb578` (nnMain's 1920x1080) |
| `totk.cameraAspect` | `f_80700120+0x628`, after `ldr s0, [x19, #0x140]` | a 16:9 s0 = the picture's ratio | set `aspect`, `main+0x628c74` |
| `totk.cameraAspectSetup` | `f_80c5d3c4+0x1a8`, after `ldr s0, [x22, #0x68]` | the same | `main+0xb43460` |
| `totk.viewportAspect` | `f_820a5244+0xf4`, after `fdiv s0, s0, s1` (then `str s0, [x8, #0xb0]`) | the same | `main+0x1ff04f4` |
| `totk.viewportAspectOther` | `f_8261d1b8+0xf4`, the same routine's copy | the same | `main+0x253fbb0` |
| `totk.cameraFov` | `f_80700120+0x5f0`, after `ldr s0, [x19, #0x13c]` | s0 *= the field of view's factor | set `fov`, `main+0x628c3c` |
| `totk.cameraFovSetup` | `f_80c5d3c4+0x174`, after `ldr s0, [x22, #0x64]` | the same | `main+0xb4342c` |
| `totk.mapIcons{Left,Right,Bottom,Top}` | `f_80912428+0x134/0x150/0x15c/0x168`, after `mov w10, #-960.0 / 960.0 / -540.0 / 540.0` | w10 = the screen's half size, same sign | set `mapview`, `main+0x735b00..34` (icon records) |
| `totk.mapCaves*` | `f_809130d4+0x50/0x68/0x74/0x80` (w8) | the same | `main+0x736310..40` |
| `totk.mapDungeons*` | `f_821b4b94+0x54/0x6c/0x78/0x84` | the same | `main+0x20f6f64..94` |
| `totk.mapNames*` | `f_821b7a84+0x58/0x6c/0x78/0x84` | the same | `main+0x20f9de4..10` |
| `totk.mapLocations*` | `f_821b7fb8+0x58/0x6c/0x78/0x84` | the same | `main+0x20fa308..34` |
| `totk.mapKoroks*` | `f_821ba49c+0x94/0xac/0xb8/0xc4` | the same | `main+0x20fc760..90` |
| `totk.mapReliefs*` | `f_821bcb78+0x94/0xac/0xb8/0xc4` | the same | `main+0x20ff13c..6c` |

How they were found: the camera sites by their loads and stores into sead's perspective projection (+0x98..+0xb4) with
the fov load 0x38 (0x34) bytes before the ratio's, as on Switch 1; the viewport routines as the two `fdiv s0, s0, s1;
str s0, [x8, #0xb0]` after a `strb w9, [x8, #8]` dirty flag (the routine exists twice, identical but for its calls: its
signature is its call at +0x8c, a guard checks the fdiv); the map tests as the eight functions with movz of -960.0 and
960.0 within 12 words, in Switch 1's order. The eighth, `f_82038488`, is a world marker's on-screen test (its bounds are
the grid that spans the whole screen already) and is left alone. The picture sizes: the only `movk #0x5a0, lsl #32`
stored to +0xb68 is the display settings object made by the "ApplicationPackage" factory case of `f_80d72a28`, the same
object (+0xb68 picture, +0xb70 scene) Ocarina of Time's widescreen sites change (`wide.outSizeOther`, `wide.sceneSize`);
the only `movk #0x870, lsl #32` is nnMain's window size, as Ocarina of Time's `output.windowSize`.

## Runs

All from the pristine test save (Continue `22:A,26:A,30:A`, `HOS_INPUT_FRAME_CLOCK=1`), shots at the picture's shape
(`RX_VK_SHOT_W`/`_H`).

| Run | Settings | What it showed |
|---|---|---|
| `display-1` | 3440x1440 Output, main's behaviour | `nvn: window crop 0,0 2560x1440`: the 16:9 picture whole, in bars (H9) |
| `display-2` | 3440x1440, this branch | `picture 3440x1440 (2.3889)`, `window crop 0,0 3440x1440`; layouts: 475 edits written, 0 left; the shrine at 60 fps, the world wider at the sides, hearts and minimap at the screen's edges, the load dialog's background full width |
| `display-3` | 3440x1440, map | the shrine 21:9 undistorted, the place name card at the left edge; the full map as wide as the screen with names at its right part (Trilby Plain, Zelo Pond), the time and position at the right edge; the loading screen's map from the left edge, its side panel to the right edge |
| `display-4` | 5120x1440 (32:9) | `window of 2 textures, 5120x2160`, crop 5120x1440, 475 edits; the shrine 32:9 undistorted, the HUD at the corners, 60 fps |
| `display-5` | 3840x2160 (4K), Render resolution 100 % | `picture 3840x2160, scene 3840x2160`, window crop 3840x2160, 60 fps in the shrine, picture and HUD right; no out-of-memory with the game's own HeapDef. Some targets stay 2560x1440 (with their 1280x720 / 640x360 / 320x180 chain: the bloom or another post chain sized from another 2560x1440 the sites do not reach, see Left) |
| `display-6` | 2560x1440, `HOS_TOTK_SCENE_PCT=50`, full-size shots | `scene 1280x720`; the shrine at 60 fps, edges visibly softer in a 2560x1440 shot (Link's bow); no 100 % shot of the same frame to set beside it (the GPU queue was busy), so only the log and that softness show the scene size took |

## Ruled out

- Longshot's widescreen system mod for TotK: its HUD work is Ocarina of Time's panes and screens, its sites OoT's; TotK's
  UI is BFLYT layouts, which TotK Recomp's layout edits already cover.
- Rewriting the layouts at the build (a finish step): the shape is a run's (the Output resolution, the monitor), so the
  host makes the archive at the first open, about 0.1 s.

## TotK Recomp's quality sets on the Switch 2 build (not ported here)

What was checked in the Switch 2 main, by the Switch 1 sites' constants and shapes; none of these is ported by this
branch.

| Set | Switch 1 1.4.3 | Switch 2 Edition | Worth porting |
|---|---|---|---|
| `cascade` (shadow cascade ends) | 20, 40, 80, 160 m stored by the depth shadow parameters' constructor | the same four constants in the same order, (`mov w8, #20.0` at `0x8082e25c`, then 40, 80 and 160 every 0x88 bytes) | yes: the Switch 2 Edition keeps Switch 1's distances |
| `shadow` (fixed sun shadow map size) | `add w11, w11, #7` rounding in the shadow map's sizing (1.2.1 `main+0xd0760c`, page +92) | the shape was not found (the only `add w11, w11, #7` are a layout's size walk); the Switch 2 Edition is reported to draw sharper shadows, not checked | look first, compare a shot |
| `grass` (grass range, map 62.5 m) | 62.5 m, 256 and 128 texel maps | 62.5 (`0x427a0000`) is still made in five places (`0x8069df7c`, `0x8091e518`, ...): likely the same range | likely yes; check the texture sizes |
| `output`, `scene` | the output and scene sizes | done here, by TotK's own sites (`totk.canvasSize`, `totk.sceneSize`, `totk.windowSize`) | done |
| `fixres` (dynamic resolution held at 100 %) | the controller's epilogue `mov w9, w23` | not found: no `mov w9, wN` before a packed return, no 0.9 / 0.8 tier pair outside a parameter object's defaults (`f_80bac07c`) | needed with a fixed Render resolution, see Left |
| `steady` (load-dependent quality off) | the graphics settings setup's list walk | not looked for | after the above |
| `fade` (fades above 60 fps) | `fcvtzs; add` increments of trunc(2.1 * ratio) | not looked for; matters only above 60 (fix/realtime2's) | yes, with the real-time step |

## Left, and where to look

- **(Solved by fix/dynres: the scene buffer's 2560x1440 limit, site `totk.sceneLimit`.)** **Targets still sized 2560x1440 at a 4K picture** (run `display-5`: a 2560x1440 colour target with a 1280x720,
  640x360, 320x180 chain). Some post-process chain takes its size from another constant than the display settings
  object's; find which pass draws into it (`RX_VK_PASS_TRACE_AT`, `RX_VK_TRACE_TEX=2560x1440`) and the code that sizes it.
- **150 % (supersampling) was not run** (`HOS_TOTK_SCENE_PCT=150`): the game's own upscaler would take a scene larger than
  its picture; whether it scales down cleanly is not known.

- **(Found by fix/dynres: `f_806d8580`, held at 1.0 by `totk.dynresScale`.)** **The game's dynamic resolution** under a fixed Render resolution: not found (above). With a fixed share the scene
  (+0xb70) is that share of the picture, but the game may still step it down. Start from the readers of the display
  settings object's +0xb70 together with +0xb68 (`f_804bf244`, `f_80821f8c`, `f_80826100`, `f_808ad5a0`, ...: 28
  functions read both from one base) and look for a scale multiplied into the scene's size per frame; a frame's pass trace
  (`RX_VK_PASS_TRACE_AT`) says the size actually drawn.
- **A live Render resolution change**: TotK sets its render size once, at the start (the display settings object is made
  once); a change takes effect at the next start. TotK Recomp calls the game's render-size setup again at a present
  (1.4.3 `main+0x585bd0(renderer, force)`); its Switch 2 counterpart is not found.
- **The texture heap at large pictures**: 3440x1440 and 5120x1440 ran with the game's own HeapDef. TotK Recomp grows
  `DynamicTextureAllocatorMem` and `Graphics` with the output (its `res_heapdef_build`); the Switch 2 file is
  `System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs`. Grow it the same way (through `hos_ultrawide_redirect`, which
  serves any rewritten RomFS file) if a 4K or larger picture runs out.
- **The HUD's width setting in the Insert menu**: `HOS_TOTK_HUD_WIDTH` is a switch; the widescreen mod's `hud_layout`
  row (Screen's edges, Middle 16:9) is held on TotK with its mod. A row of TotK's own, or that mod's row read by name as
  the field of view is, would give it a place.
- **A mod's own layout archive** is replaced by the rewritten game archive (the redirect comes after the mods' paths):
  TotK Recomp edits a mod's copy instead (`make_romfs_patches.py --archive`, edits it cannot make left out).
- **Movies** (when they play) are drawn by the game into the picture; their shape at 21:9 was not seen (no movie plays yet).
- The inventory (Pause menu) was not shot at 21:9 or 32:9 (the scripted presses fell during the slow first load); its
  layouts are among the 475 edits (`PauseMenuOverlay_00`, `Pouch_00`, the side decorations at the screen's edges).
