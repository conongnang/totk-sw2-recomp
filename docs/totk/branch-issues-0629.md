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

**Not known**: the gain on the reporter's 9800X3D and RTX 5090. Ask for a log of the same spot, and one with `RX_VK_UB_INDEX=0`.

- `ub-sky1` is not a measurement: it stood on the map screen (583 draws). Check the draws of both sides before believing an A/B.
- The scene: the profile `work\profile-skyisland`, whose save loads there, run by `work\ub-sky.ps1` (neither is tracked). The logs are in
  `work\issues-0629\`.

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
