# The open GitHub issues after v0.6.2: 29, 24, 21, 30

Branch `fix/issues-0629`, 2026-12-29. Ryzen 9 9950X3D, RX 9070 XT, driver 26.11.2. Issue 31 has its own page, [branch-bloodmoon31.md](branch-bloodmoon31.md).

## Issue 29, low GPU use at high settings: the second cause

v0.6.2's fix (the camera block's copy) was right but not the reporter's main cost. Their logs, at 9,650 draws and about 810 uniform updates a
frame: 18.3 ms of a 20 ms frame on the render thread, 14 ms of it in "commands", with DLSS and without.

TotK changes small uniform blocks between draws (`NOP_UPDATE_UB`), 500 to 800 times a frame in heavy places. The pending updates sat in one list,
two or three frames of them. Each new update emptied the caches in front of it, so nearly every buffer under or near an updated one walked the
whole list again: 7.75 million visits in a frame modelled on theirs (`tests/test_ub_index.py`).

Now `gpu/vk/ub_index.h` notes each update under the 1 KB blocks it writes, and a lookup reads its own blocks' notes: 1,165 visits, the same bytes.
`RX_VK_UB_INDEX`: 1 (default), 0 the old walk, 2 both, compared and logged.

Flipped every 3 s within one run (`HOS_AB`), alone on the PC, 1440p, shadows 3072 and 400 %, grass 200 %, draw distance 150 %, Steady detail:

| Place | Draws, updates a frame | Old walk | Index | |
|---|---|---|---|---|
| Great Sky Island, V-Sync off (`ub-sky2`) | 5,710, 555 | 124.3 fps, p99 10.1 ms | 174.2 fps, p99 6.7 ms | +40 % (the mean's 95 % interval: 2.27 to 2.34 ms) |
| The Depths, held at the screen's 144 Hz (`ub-ab1`) | 3,150, 821 | 135.1 fps, p99 11.1 ms | 144.0 fps, p99 7.9 ms | the gain is cut off by the screen |

At Great Sky Island the render thread's time in commands went from 4.1 to 1.9 ms a frame. Compared in the game
(`=2`), no lookup differed: 134 million at Great Sky Island with Link walking and the camera turning (`ub-check4`), 16.8 million in the Depths
(`ub-check1`).

The same on Linux (2026-12-29: v0.7.0's AppImage, Mesa 26.3.3, 4K output, FSR 3.1 at 100 %, highest shadows, cap 144, the PC otherwise quiet):

| Place | Draws a frame | Old walk | Index | |
|---|---|---|---|---|
| The pond under the arch, Great Sky Island (x 400, z 1435), default grass distance | 7,470 | 51.8 fps, p99 21.1 ms | 107.8 fps, p99 10.1 ms | +108 % |
| The same, grass distance 200 % | 6,980 | 51.7 fps, p99 21.6 ms | 112.0 fps, p99 9.8 ms | +117 % |
| The Temple of Time's south-west rim (x 420, z 890) | 5,720 | 100.9 fps, p99 11.6 ms | 117.7 fps, p99 9.2 ms | +17 % |

At the pond the time in commands went from 9.5 to 2.3 ms a frame; nothing else changed. So the old walk's cost is the scene's, not only
the draws'. With the index no single part holds the frame at the pond: 9.3 to 9.8 ms, of which the GPU 6.9 ms, the render thread's draws 3.9 ms,
and the game's main thread waits for the GPU in 36 % of its samples. v0.4.2 at the same place: 51 fps, 9.5 ms of it in descriptors.

The reporter's exact ledge was not found: their pictures show no coordinates or map. These places are in the same area.

**Not known**: the gain on the reporter's 9800X3D and RTX 5090. Ask for a log of the same spot, and one with `RX_VK_UB_INDEX=0`.

- `ub-sky1` is not a measurement: it stood on the map screen (583 draws). Check the draws of both sides before believing an A/B.
- The scene: the profile `work\profile-skyisland`, whose save loads there, run by `work\ub-sky.ps1` (neither is tracked). The logs are in
  `work\issues-0629\`.

### The ledge the opening jump starts from: FSR's work per draw is the limit

Found by the maintainer (2026-12-29): x 373, height 2333, z 1563, the camera straight down on the whole of Great Sky Island. 8,050 to 8,130 draws and
some 1,200 passes a frame. Same PC and settings as the Linux table above; one run a line, the frame rate of its last 360 frames, but for the A/Bs.

| v0.7.0 at the ledge | fps | Render thread in submits, ms a frame |
|---|---|---|
| FSR 3.1 at 100 % (four A/B runs' normal side: 74.7 to 75.6) | 75 | 9.6 to 9.8 |
| The same, FSR's Performance resolution | 77 to 83 | 9.7 |
| The same, `RX_VK_TOTK_OBJ_MOTION=0` | 88 to 90 | 7.2 |
| The same, `RX_VK_TOTK_OBJ_MOTION=0 RX_VK_TOTK_JITTER=0` (a test: FSR needs the jitter) | 96 | 6.1 |
| The game's own anti-aliasing (`dlss=0`) | 106 to 110 | 6.1 |
| No upscaler (`dlss=6`) | 117 | 5.9 |
| Shadow distance 100 % for 400 % (7,490 draws) | 74 to 77 | 9.1 |
| v0.4.2, FSR 3.1 at 100 % | 61 to 63 | 11.2 |

- The GPU is not the limit: 8 to 10 ms of a 13.3 ms frame. The game's main thread spends 67 % of its samples in `wait_inner`.
- `HOS_AB` within one run: `RX_VK_UB_INDEX=0` 75.6 to 67.5 fps. `RX_VK_TOTK_FRAME_AHEAD=1` and `RX_VK_SELF_READ_PASS=0`: no difference shown. (How many
  frames the first let go ahead is not known: its count is logged every 3,000, and the run had fewer.)
- Object motion here: 5,500 draws that write the scene's depth, 4,096 noted (`totk_motion.h` `kFrameShots`), 1,080 left out for room; 4,027 of the noted
  stood still and 55 were drawn again. So nearly all of its cost (1.2 ms noting, 0.5 ms drawing) is spent on things that do not move, and what
  moves among the draws left out gets the camera's motion alone.
- **Fixed after v0.7.0** (2026-12-29): a draw is first asked whether its blocks are the bytes it had the frame before. If so it is done: nothing
  more of it is kept, and it is not paired. Tables and lists are used again from frame to frame, and the limit is 8,192 draws
  ([branch-motion.md](branch-motion.md)). The same ledge and settings, two runs each, in turn, the renderer the only difference:

| At the ledge | Before | After |
|---|---|---|
| fps, mean of each run's last eight log lines | 74.0, 72.0 | 79.7, 79.2 |
| Render thread in submits, ms a frame | 9.7, 9.9 | 8.7, 8.6 |
| Object motion, ms a frame: noting, drawing | 1.19, 0.49 | 0.90, 0.10 |
| Draws noted; left out for room | 4,096; 1,082 | 5,170; 0 |
| Draws drawn again | 51 | 49 to 51 |

- What is left of object motion's cost is mostly reading each draw's blocks, which is how a movement is seen.
- **FSR's other work per draw, fixed after that** (2026-12-29, `tests/test_fsr_draw_cost.py`, `tests/test_draw_ahead.py`):
  - the scene camera's copy with the jitter in was changed where it lies, in the card's memory, and each word read back there is a trip over PCIe:
    31 copies a frame took about 0.8 ms (`totk_taa.h` `jittered_copy` only writes there now);
  - which engine runs and the jitter's phases were asked for at every draw, 16,202 and 8,101 times for 8,101 draws: once a frame now, so a change of
    the Upscaler row reaches the draws at the next frame;
  - the camera's copy was pushed again for every draw (`ahead_draw.h` `bind_desc`): only when it changed now;
  - each noted draw asked under a lock which vertex formats the card has: only a pipeline made for a draw does now.

  FSR 3.1 at 100 %, the camera straight down, all on one day, the renderer the only difference between the second and third line:

| At the ledge | fps | Render thread in submits, ms a frame | GPU, ms a frame |
|---|---|---|---|
| v0.7.0 (one run) | 76.8 | 9.4 | 7.9 |
| Object motion's fix (three runs: 82.2, 83.2, 81.8) | 82.4 | 8.8 | 7.8 to 8.1 |
| This too (two runs: 89.3, 90.7) | 90.0 | 7.6 | 7.6 |
| This, `RX_VK_TOTK_OBJ_MOTION=0` (one run) | 98.0 | 6.1 | |
| This, no upscaler (`dlss=6`; one run) | 118.6 | 5.8 | 6.1 |

  **With the release files of v0.7.0 and v0.7.1**, in turn on the same day, the same view and settings: 71.3 and 73.3 fps against 80.9, 85.1 and
  81.4: about 14 % more, both lower than in the table above. The release's notes quote these (72 to 83).

  Looking at the horizon from there, one run each: 85.4 to 89.0. The picture is right standing there and with Link swimming in the pond as the camera turns.
- **What is left between 90 and 118 fps** is no single thing: 1.5 ms of it the GPU's own (the upscale), about 1.4 ms object motion on the render thread.
- **How TotK Recomp and Longshot do it**, read for a ready fix (2026-12-29; TotK Recomp's `origin/dev`, Longshot's `2b898498`): there is none to take.
  Longshot's jitter and motion are Ocarina of Time's own, and its recent FSR work is of the shaders, the GPU's time. TotK Recomp puts the jitter
  into the game's own camera, so no draw needs a copy; the copies cost next to nothing here now. It also leaves terrain and grass out of object motion (a position that
  reads only c14 to c16). Tried here: nothing to see beyond the runs' spread, as those draws are few at the ledge.
- **Tried, and not kept:**
  - telling what stands still by the memory pages' write stamps, without reading the blocks: true for 75 % of the draws, and no faster (89.2 fps);
  - **a frame ahead of the GPU** (`RX_VK_TOTK_FRAME_AHEAD`, TotK Recomp's default). With its guards off it gave 117 to 124 fps, which is not to be had: at that
    wait the frame's own submission is still stopped at an event the game's CPU signals, so the game went on while its frame was not recorded yet. Made to wait for
    the recording first, as the rule says, it gives nothing (86.7 fps): the recording is the limit, not the GPU, and the game's readbacks then wait
    1.2 ms each. The switch stays off. **It has a hole**: with no read of guest memory in place since the last, it goes ahead while the frame is stopped and not recorded
    (it did so in some frames here). Before anyone uses it, it must wait until no stopped submission is as old as the asked value.
- **What could still gain much there** is recording a frame's draws on several threads (TotK Recomp has it, `TOTK_REPLAY_WORKERS`, off by default). It is a large
  change to the replay, not begun.
- A run whose camera press comes while the save still loads looks at the horizon, with nearly the same count of draws: look at the picture before
  believing a number.

## Issue 31's second report: the Purah Pad camera's aim "always off-center" for the Compendium

Not shown here, and no fault of ours found (2026-12-29, RX 9070 XT, RADV; the reporter's card, screen and settings are not known). What was looked at:

- **What the detector reads** (`b71d1329e133f13c`, then `749bbb4374cd9bf3` three times): a grid of 64x64 cells over the photo's frame, 4x4 texels of
  the ID picture a cell. Fitted from the raw pictures of a frame, its middle is the ID picture's middle within half a pixel, in the game's own 2560x1440 and at
  4K with the Render resolution at 50 %.
- **Where the objects are drawn in the ID picture**: on the object as the screen shows it, in those two and at 1080p with the resolution on Auto.
  At 4K (100 %) and in ultrawide the ID picture was too large for the dump; at 4K a sweep across a thrown sword picked it over a like stretch as at 1440p.
- **The photo**: the same framing at 4K, 1440p and 1080p, in the album and in the Compendium's `temp_Detail.jpg`. **In ultrawide (3440x1440) the photo is
  the whole wide picture squeezed into 16:9**: centred, but narrow. Not fixed.
- **The vote itself** gives here, to the last count, what the native code read by hand gives. The three steps read exactly on texel borders, and take the
  upper texel, on RADV and llvmpipe alike. Coordinates low by a millionth of the picture would move the aim by 11 of the 64 cells to one side: a card
  that does so would show just this report. None is known to, and there was no other card to ask.
- **Nintendo's code can miss what is dead in the middle.** The first sample of an object is noted but never made the best, so a lone vote counts for
  nothing. A small object in the middle is cut in four, one vote to each quarter, and is not picked; to the side it can be. A block of 8 of the 64 cells
  (about 105 pixels at 1440p) is missed dead centre, one of 10 is picked. It is so in the native code, so most likely on the console too: left as it is. Zooming in
  helps. 4K picks thin things a little less often than 1440p (82 % against 90 % for a sword in the middle, replayed from one picture).

Wanted from the reporter: the card, the screen's shape, the resolution row, a screenshot with the object in the circle.

## Issue 24, Linux: two files did not compile

`host/prompts_totk.c` used Windows calls that `host/posix/windows.h` does not have, and `vk_memory.cpp`'s verify walk gave `std::max` two types.
Both are fixed. `tests/test_host_names_linux.py` reads every host file Linux builds against the names the shim has, so the next one fails here.
Built on Linux since (2026-12-29): a third fault, at the link, is in [linux-release.md](linux-release.md).

## Issue 30, a crash at the start with an empty report

The cause is unknown: the issue holds no report. The crash window's link said "the report is pasted below" and only put it on the clipboard. The
issue it opens now names the crash and its stack by itself and asks for the report. The log seems to have ended before the graphics card was named.

## Issue 21, squares and dotted lines on an RX 7900 XTX

Not shown on this card either: [branch-floor21.md](branch-floor21.md). v0.6.2 has the likely fix; the reporter ran v0.6.1.

## The tests on a PC without g++

46 checks here call `g++` or `cc` by name or by default. With small programs of those names that pass the line on to llvm-mingw's clang, the whole
suite runs: 879 of 880 pass. `test_walk_key` fails on `main` too (clang 23 warns of a variable the test only sets, `look_x`).
