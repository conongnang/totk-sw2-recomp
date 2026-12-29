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

- What is left of object motion's cost (off: 88 to 90 fps) is mostly reading each draw's blocks, which is how a movement is seen.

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
