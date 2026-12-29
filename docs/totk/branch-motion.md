# fix/motion: per-object motion, and the HUD in generated frames

The upscalers and the frame generation had only the camera's motion in TotK, and the frame generation moved the HUD with
the picture. Both are now on by default and were seen in the game with AMD's FSR 3.1 (2026-12-24, "What the runs showed"). The
PC has an AMD card, so NVIDIA's frame generation cannot be checked on it at all.

## The HUD in generated frames

- **The gap.** The picture without the HUD (`framegen_hud_before`) was only copied at the end of Ocarina of Time's upscale,
  which TotK never reaches. AMD FSR 3.1's frame generation had no depth or motion in TotK either, so the renderer's own
  interpolation made every frame (branch-realtime2.md: "0 made by FSR 3.1").
- **What changed.** The copy is made where TotK's picture is whole and the HUD not on it yet, the place the ReShade presets
  use (`vk_draw.cpp picture_done`; TotK Recomp's idea, 1ca04a44). NVIDIA's side now takes a picture that is a corner of a
  larger texture, as TotK's is. `RX_VK_TOTK_FG_HUD=0` turns the copy off. `RX_VK_TOTK_FG_INPUTS` (on; 0 as before) gives FSR 3.1
  its depth, camera and motion; without it the HUD copy does nothing on an AMD card.
- **Checked** by `tests/test_totk_filters.py` and `tests/test_dlssg_hudless.py`, which both fail on the old sources.

## Per-object motion (`RX_VK_TOTK_OBJ_MOTION`, on)

- **How.** While the scene is drawn, each solid indexed draw is noted with the bytes of the uniform blocks its position reads.
  Where the chain has made the camera's motion, the draws are paired with the last frame's. Those whose blocks changed a
  little are drawn again into the motion image, with a variant of the game's own vertex shader that computes the position from
  both frames' blocks. The scene's depth decides which pixels take it. The method is TotK Recomp's `vk_mvobj_*`.
- **Files.** `totk_motion_spirv.h` makes the variant, `totk_motion.h` keeps and pairs the draws, `vk_totk_motion.cpp` and
  `shaders/totk_motion.frag` draw. The translator is untouched, so no program is translated again.
- **What stands still** is nearly every draw, so that is asked first (`still_in`): the same draw of the frame before with the same
  bytes in the blocks that move with it. Such a draw keeps those blocks for the next frame and nothing else, and is not paired.
- **Limits a frame.** 8,192 draws noted (4,096 up to v0.7.0; the opening's ledge has 5,500), 512 drawn again, 16 MB of blocks. Variants and pipelines are made on the workers behind
  the game's own builds, and a draw without its pipeline is left out.

What the 28,983 vertex shaders in this PC's shader store say (read, not run):

| | Shaders |
|---|---|
| A variant can be made; all pass SPIR-V's validator | 4,045 |
| ... reading the bones (c5) | 2,917 |
| ... reading the object's place (c7) | 3,819 |
| None: the position's part of the shader samples a texture | 2,773 |
| None: it reads a storage buffer or push constant, or has helper functions | 186 |
| None: no scene camera (interface, effects, shadows) | 21,979 |

The banks mean what they mean on the Switch 1: c4 the camera, c5 the bones, c7 the place, c6 and c14 to c16 terrain and grass.
Materials and wind (c9, c11, c13) stay this frame's in both positions, as TotK Recomp found necessary.

**Known to be left out:** shaders in the "none" rows (part of the foliage), cloth or anything whose vertices the game rewrites,
quads, indirect draws, and pixels an object uncovers.

## What the runs showed

Lookout Landing, FSR 3.1 as the Upscaler and as the Frame generation, 1280x720, RX 9070 XT:

- **The draws.** Of about 2,900 that write the scene's depth, 1,514 were noted, 1,239 stood still, 135 were drawn again, 135 were
  new and 6 another object's. 278 variants were made, 72 programs have none.
- **The picture.** Pictures of the made frames (`RX_VK_SHOT_MADE=1`) while running in a circle with the camera turning: without
  it Link is smeared into the ground, with it he is as sharp as in the game's own frames. The hearts, the map and the text
  stand still in both.
- **FSR 3.1 made every frame** (600 of 600), each with the HUD layer.
- **The cost**, two pairs, each run alone: 9.95 ms against 8.66 ms a frame on the render thread, 5.9 against 5.8 ms on the GPU.
  Since then a draw is looked up once, and a model of one copy is paired without lists.
- A second game on the same game folder runs without the program cache, and has no variants ("its SPIR-V is not kept").

## How to check it

FSR 3.1 as the Upscaler, at Lookout Landing among people, then riding a horse; two minutes each.

1. `RX_VK_TOTK_OBJ_MOTION=count` draws nothing. Every 600 frames the log has `vk: object motion: a frame: ...`. "noted" should be
   hundreds, "still" most of them. If "write the scene depth" is near 0 and "do not" is large, the depth rule in
   `vk_draw.cpp totk_motion_check` is wrong. If "new" is most of "noted", the pairing is.
2. `RX_VK_TOTK_OBJ_MOTION=1 RX_VK_DLSS_DEBUG=motion` shows the motion. Standing still, people must be coloured and the ground and
   walls black. Coloured walls mean a wrong pair.
3. `RX_VK_TOTK_OBJ_MOTION=1` alone, against unset: trails behind people and the horse. The log line gives the milliseconds.
4. `RX_VK_TOTK_OBJ_MOTION_TRACE=600` with any of these lists one frame's draws: program, banks, place, movement, changed banks.
5. For the HUD: Frame generation by FSR 3.1 with `RX_VK_TOTK_FG_INPUTS=1`, turning the camera; hearts and the minimap must not
   smear. `vk: fsr3fi: of the last 600 presents N made by FSR 3.1, ... with its HUD layer` must not be 0.
