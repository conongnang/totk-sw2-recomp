# fix/perf: native zstd for TotK, GPU memory blocks made ahead of need

Branch `fix/perf` (worktree `D:\git\totk-sw2-wt\perf`), 2026-12-10. Two performance gaps from TotK Recomp
(docs/totk/recomp-audit.md ranks 19 and 20: P029/H032 and S54). Rank 21 (R011, demote vs terminate) is not started.

## 1. TotK's whole-buffer zstd decode on the host (P029, H032)

- **The site.** `zstd.frames` gets a `builds.6fc84352` entry at `f_803a8de0` (main+0x388de0), TotK's
  `ZSTD_decompressMultiFrame`, checked by its own signature at +0x20. `ZSTD_decompress_usingDDict` (`f_803a8dc0`) moves
  x5 to x7, zeroes x5 and x6 and tail-branches into it, so one entry hook takes all eight calls in main. TotK Recomp
  patches the same eight calls in 1.4.3. Its DCtx and DDict are laid out as Ocarina of Time's (zstd 1.4.x: the format at
  +0x7110, the DDict's dictID at +0x6840, entropy tables 0x18..0x6840), so `hos_zstd_frames` reads them unchanged.
  The callers' prologue (`str xzr,[x0,#0x7110]` ...) and the DCtx's `rep` at +0x683c confirm the layout.
- **Callers left to the game's decoder** (TotK only, `hos_game_is_totk`), as TotK Recomp's `runtime/ov_zstd.c` does:
  - the static-context caller `f_8071a228` (1.4.3's main+0x547964), told by its return address 0x8071a2cc. With that
    context the game's zstd rejects some valid frames, and the game relies on the answer. In a run it took 170 calls;
  - calls in place (the input inside the output room);
  - frames libzstd refuses: the game's decoder answers.
- **`HOS_ZSTD_CHECK=1`** (TotK) decodes each call both ways: libzstd into a buffer of its own, then the game's decoder
  through `game_call`, with the site inside it answering 0. The game's result is kept and mismatches are logged.
- The stream decode (`zstd.stream`, OoT's `f_80115c80`) has no counterpart in TotK. Its signature is not in the image,
  and TotK Recomp patches none.
- **Logs.** `zstd: N whole-buffer decodes on the host ...` at the first call and every 4096th, plus the fallbacks.

Check run (`run-perf-check`, HOS_ZSTD_CHECK=1, Continue to Lookout Landing then 80 s of walking):
**40,960 decodes, 0 differed**. 945 MiB in, 2,237 MiB out. libzstd took 2.9 s and the game's lifted decoder 11.6 s for
the same calls, about 4x slower. 170 calls went to the game's decoder (the static-context caller).

## 2. GPU memory blocks made ahead of need (S54)

`gpu/vk/vk_vma.cpp`, rules in `gpu/vk/vram_headroom.h`. It follows the idea of TotK Recomp's `runtime/vk_headroom.c`
(d1149e5), written anew for Longshot's pools:

- VMA's `vkAllocateMemory` is wrapped and timed. A block of 8 MB or more made by any other thread wakes the headroom
  thread for its memory type. After that the thread checks the type every 500 ms.
- A check asks for half a block in each textures' pool (large 32 MB, small 32 MB) of that type, and in VMA's default
  pool for each device-local type. If there is room, the allocation lands in an existing block and is freed at once.
  If not, VMA makes a new block on this thread, and the allocation stays as that block's anchor (the previous anchor
  is freed). So at most half a block per pool is held back.
- No spare block is kept while the heap's use plus two blocks is above 85% of the budget, or for 30 s after any
  allocation failed.
- The thread frees under `reap_mu` and only while no compaction pass is open (VMA's rule for the allocations a pass
  offered). A pass ignores an anchor because it is no texture (`image_compact_ignore`).
- `RX_VK_HEADROOM=0` turns it off. It is never on with an integrated GPU.
- **Logs.** Per run: `vk: memory blocks (...)` with blocks made on the game's threads, by memory type, with ms and the
  slowest, and the blocks made ahead; `vk: memory block of N MB ... made on a game thread: X ms` for each block of
  10 ms or more; and the memory types' flags.

## Measurements

RX 9070 XT, `-Exclusive`, profile-totk pristine, `-FastUntil 1250`. The script presses Continue (Lookout Landing),
then 80 s of LUP with two camera turns, 150 s cap. Same build for every run, configured by switches:

- A: `HOS_NATIVE_ZSTD_FRAMES=0 RX_VK_HEADROOM=0`, main's behaviour for TotK;
- B: native zstd only;
- C: both (the branch's default).

"Load" is the seconds from the end of the fast-forward to the world (the first 120-present line with more than 2000
draws, interpolated). Hitches are the vi present intervals from 4 s after the world to the end. Memory blocks come from
the last `memory blocks` line, printed at every 16th block on the game's threads.

| run | load s | intervals 17.8-22 / 22-30 / 30-40 / >40 ms | slow submits | blocks on game threads (type 0) | ms in them | made ahead |
|---|---|---|---|---|---|---|
| A1 | 12.58 | 26 / 13 / 0 / 5 | 20 | 128 (95) | 500 | 0 |
| A2 | 15.98 | 23 / 11 / 0 / 0 | 8 | 128 (95) | 348 | 0 |
| B1 | 12.45 | 41 / 14 / 1 / 0 | 16 | 128 (97) | 358 | 0 |
| B2 | 12.88 | 90 / 20 / 2 / 1 | 1 | 128 (95) | 415 | 0 |
| C1 | 12.20 | 15 / 1 / 0 / 0 | 5 | 96 (73) | 253 | 39 |
| C2 | 11.81 | 5 / 0 / 0 / 0 | 4 | 96 (71) | 242 | 35 |

Read:

- **Headroom.** Frames over 22 ms after the world fell from 15-23 a run (A, B) to 0-1 (C). Frames of 17.8-22 ms fell
  from 23-90 to 5-15. A quarter fewer blocks are made on the game's threads, and 30-40% less time is spent in them.
  On this AMD card a block takes 2-56 ms, not the 170 ms the old comment gives for 128 MB blocks: the textures' blocks
  are 32 MB now.
- What the headroom does not cover: type 3 (HOST_VISIBLE|COHERENT|CACHED, the readback and capture arenas), 17-20
  blocks and 120-270 ms per run. Those are host memory types, which TotK Recomp leaves out too. A next step if they show
  as hitches.
- **zstd.** Load to the world goes from 12.6 (A1; A2's 16.0 is an outlier) to 12.4-12.9 (B) and 11.8-12.2 (C). That is
  at most half a second and within noise at this granularity. Most decoding happens in the background after the world
  is up. The check run measures the CPU directly: 8.7 s less lifted decoding on the loader threads over the run.

## Tests

- `tests/test_native_zstd.py`: new TotK cases. The static-context caller is left to the game (nothing written), another
  caller is decoded, a call in place is left (outside TotK it is still the host's), a refused frame is left, and check
  mode keeps the game's decoder's result with the site inside it answering 0. Two new broken copies fail. Python 3.14's
  `compression.zstd` stands in when python-zstandard is missing.
- `tests/test_vram_headroom.py` (new): the rules compiled and run, and vk_vma.cpp's wiring checked.
- `tests/test_blocks_at_start.py`: both textures' pools are handed to the headroom with their block sizes.
- `cargo test -p sites` passes. `tests/test_switch_table.py` fails on main's own missing rows (HOS_TOTK_GUARDS,
  HOS_TOTK_HAND_SCALE...), not on this branch's two new rows.

## What is left

- R011 (demote vs terminate): not started. It is an Eden IR pass and changes the translator stamp, so the shaders
  must be prepared again. Put it behind a switch, default off, until GPU time is measured and the picture compared.
- The headroom for host memory types (type 3) if their 120-270 ms per run shows as hitches.
- A finer load-time measure (a log line at world-up) would settle the zstd load gain.
