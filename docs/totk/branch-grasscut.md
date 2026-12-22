# Grass cut with nothing flying off (2026-12-22)

Reported on v0.4.2 (RX 9070 XT, Linux): a swing cuts the grass, but no blades fly off; bushes and flowers are right.

**Cause**: the game draws what grass stands round Link into a cut map (128 x 128 linear RGBA8, one level, `totk.grassCut`)
every frame, and reads it from memory, with no invalidate, to know whether a swing met grass. Here the texels stayed in the
Vulkan image: `drawn_writeback.h` writes back only baked, mip-chained maps drawn in one frame, and the readback path needs
an invalidate. The memory was never written (`RX_VK_WATCH_DIM=128x128`: drawn each frame, never written back), so the game
read "no grass" at every swing. Bushes and flowers are actors and do not use the map.

**Fix**: the map is copied after each frame that drew it, and written into its memory once the GPU is past the copy, a
frame or two later, with nothing waiting (`drawn_writeback.h` `cut_map`, `vk_texture.cpp` `writeback_each`). TotK only, by
build id; the side follows the Grass distance. `RX_VK_GRASS_CUT_BACK=0`: as before. The idea that a late map is good enough
is TotK Recomp's (`bebdf1d`, its #1852); no code of it is copied. Test: `tests/test_drawn_writeback.py`.

Runs on a save in Hyrule Field's tall grass (`38:Y` draws the sword, `41:Y` and later swing):

| Run | What it showed |
|---|---|
| gon | the first swing throws blades up, which fall over about a second; a cricket jumps out |
| goff (`RX_VK_GRASS_CUT_BACK=0`) | the grass cut, nothing thrown |
| g200 (`HOS_TOTK_GRASS_RANGE=200`, map 256 x 256) | the first swing throws blades, the next over the stubs none |
| pon2, poff | 60 fps both; the render thread's jobs 3.97 and 4.17 ms a frame |

Left: the cut sound by ear (runs are muted), fire spreading over grass, Windows and NVIDIA.

Seen on the way, not this change: of two games started at the same instant, one stops at about frame 150 while its process
lives on (ModuleSystemWorker4 holds a virtual core and a mutex ModuleSystemWorker5 waits for). The same with the switch off in both; with a
0.1 s gap (one pair) or 1 s, or alone, no run did.
