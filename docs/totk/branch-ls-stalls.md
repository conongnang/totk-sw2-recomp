# Branch fix/ls-stalls: the game's threads held by the render thread

Longshot's fixes for the game's threads waiting for the render thread, the first lead for the heavy frame drops on a PC with an
RX 6800 and an i7-13700 at 4K. That PC's play logs (v0.6.1) have 20 to 100 catch-ups per 600 presents, 5 to 14 ms each. A
catch-up is one of the game's calls waiting until everything handed to the render thread before it is replayed
(`vk_replay.cpp` `wait_queue_empty`). Nothing here was run in the game: the counter below has to say which call it is.

## Which calls can end there

Line numbers are main `21a8422`'s `gpu/vk/vk_replay.cpp`. All give up the thread's virtual core while they wait.

| Place | The game's call | Waits |
|---|---|---|
| `finish` 3905, from 10255 | `nvnQueueFinish` (`host/nvn_native.c:1466`) | always, and for the GPU |
| `read_texels` 8422 | `nvnTextureReadTexels` (`nvn_native.c:1079`) | always, and for the GPU |
| `write_texels` 8468 | `nvnTextureWriteTexels` (`nvn_native.c:1075`) | always, and for the GPU, before this branch |
| `vmap_changing` 8453 | `nvnMemoryPoolMapVirtual` over mapped pages (`nvn_native.c:482`), `nvnMemoryPoolFinalize` of a virtual pool (`:402`) | the replay behind and no texture the GPU drew listed there |
| `vmap_changing` 8461 | the same | a texture the GPU drew is listed there |
| `invalidate` 4850 | `nvnMemoryPoolInvalidateMappedRange` (`nvn_native.c:451`), `nvnBufferInvalidateMappedRange` (`:599`) | a texture the GPU drew is listed there |
| `invalidate` 4844 | the same | in a live texture's storage that is not listed |
| `invalidate` 4761 | the same | its write-back is not recorded whole yet |
| `invalidate` 4540, 4681, 4683 | the same | only `RX_VK_LOG_EARLY_CHECK`, without the render thread, `RX_VK_READBACK_EXACT` |

The logs name these threads in `invalidate`: `ModuleSystemWorker1`, `3`, `4`, `5`, `MainThread`, `tera::ImageResourceMgr`. Which
threads make the other calls is not in them; the new lines say it. A present waiting for room, a present after the CPU's signal,
a fence and `replay_mu` hold the game too, and are not catch-ups.

## What the old logs say

`totk_ns2e_log.1.txt` and `totk_ns2e_log.txt`: 3,385 catch-ups, 23.0 s (the first alone 2,377, 17.4 s).

- Readbacks in textures the GPU drew (`invalidate` 4850): about 900 calls and 1.6 s in the first log, 9 % of its time. The old
  counter "in one" counts line 4844 only, so its 0 does not say there were none.
- `nvnQueueFinish`: 60 in the first log's sampled 5 s lines, 0.56 s, about 3 %.
- The other 88 % is WriteTexels, ReadTexels or remaps. The old counters do not tell them apart.
- TotK Recomp measured the same game with its replay queued (e86d6ecc): in 50 s of the sky islands `nvnTextureWriteTexels` waited
  about 270 times (1.1 s) and `nvnMemoryPoolFinalize` about 280 (1.9 s). 270 in 50 s is about 54 per 600 presents at 60 fps,
  inside the 20 to 100 seen here. This fork does not wait at the Finalize of a pool that is not virtual. So WriteTexels is the
  likely one: an inference, not a measurement here.

## Taken

| Commit | What | Switch |
|---|---|---|
| `abb232f` | **The counter**, alone and first so that it can go to main by itself: `vk: catch-ups by cause (600 presents)`, always on; a line on the thread itself with the range and the cause, once a cause between those lines, for a wait of 2 ms or more (`gpu/vk/catchup_causes.h`) | none, a log line |
| `3809cd6` | Longshot `98f6c3fdf` (#2650): WriteTexels writes the game's memory at once, its bookkeeping is a job in order with the submits | `RX_VK_TEXELS_NO_WAIT` |
| `e01fe17` | The counter's line says how many remaps waited to learn what the GPU drew there, and how many found a texture | none |
| `7c202e1` | Longshot `3bf77c86d` (#4586): the renderer's own small compute pipelines do not wait behind the game's compiles. The gate they waited at is on with AMD's own driver, so this PC has it | `RX_VK_OWN_COMPUTE_NOW` (this fork's) |
| `9246c4b` | Longshot `9477b8340` (#4590): the present pacer stays on at a held cap though the game's present waits for its main thread | `RX_VK_PACE_MAIN_WAIT` (this fork's) |
| `f33ab17`, `dbb79bd` | Longshot `5c4a74c53` (#4637): a slow shader preparation is not taken for a stuck driver | none (`RX_VK_PREPARE_STALL_S` is the limit, there before) |

`=0` is the old behaviour for the three switches.

- **WriteTexels still waits** where the GPU ever drew a texture over those pages, where one of them was ever written back from a
  mirror, and in a virtual pool. Those three do not wear off, so in a long session more calls may wait again: compare
  "n of m calls held" early and late.
- **The pacer** does nothing in the logs above: cap 240 with V-Sync on a 144 Hz display, where V-Sync paces. It is for a cap
  below the refresh. TotK's main thread signals after nearly every present there (580 of 600, 4.0 ms each, in the first log), and
  the old rule let every frame go unpaced from about 1 ms on.
- **The preparation** is not a stall in play: a list that took over 300 s on a slow disk or CPU was stopped and left unprepared.

## Left out

- **Longshot `36be0a4ca` (#4499)**, a texture's write-back leaves what the game has written since. It fixes a crash, not a stall:
  68 files, no switch, a new publishing protocol between the CPU's writes and every write-back. This fork's `flush_finish` already
  leaves the pages the CPU wrote since the image was drawn (`memory_written_runs`, `guest_swap`), which covers the common case;
  a write that lands between that check and the copy is not covered. Worth a branch of its own if a crash points at it.
- **A remap that does not wait** (`vmap_changing`). Looked at because the logs could not rule remaps out; not done, because it
  cannot be decided safely from what is known at the hand-over:
  - The wait does two things. It completes the list of textures the GPU drew, and it lets the queued submissions run on the old
    mapping: they resolve virtual addresses when they are replayed, not when they are handed over. So reads count as much as
    writes: a remap under a queued submission that samples the range would give it the new pages.
  - Render targets, clears, copies and bound textures can be read from a recording. Texture handles in general cannot: the
    renderer takes a handle from any constant buffer, and from a storage buffer through a handle program (`vk_draw.cpp`
    `handle_of`), whose contents a queued submission may write itself. Whether TotK's programs do that was not measured.
  - Counting every texture registered in the range instead is safe, but a range that is remapped has textures registered nearly
    always, so it would wait as now.
  - Making the remap a job in order needs a second page table for the render thread, and the write-back would then land in pages
    the game may already have given to something else.
  - What would settle whether it is worth that: `e01fe17`'s numbers. Remaps that wait often and never find a texture are the case.
- **ReadTexels** is left as it was: the branch fix/atlas works on `read_texels` and `write_texels` from here on (a read without the
  wait where the GPU never wrote, and only the written blocks of an atlas uploaded again). One thing to watch there: a read that
  comes too early returns wrong texels for good, and fences here can be answered before the replay is done.

## Checked

No game, no GPU, clang++ of the portable llvm-mingw. `gpu/vk/vk_replay.cpp`, `vk_texture.cpp`, `vk_xfer.cpp`, `vk_draw.cpp`,
`vk_main.cpp` and `vk_progcache.cpp` pass a syntax check with the build's own flags; nothing was linked.

- The counter: `tests/test_catchup_causes.py` (new).
- WriteTexels: `tests/test_write_texels_no_wait.py` (new, from Longshot's two, 13 ways to get it wrong each fail) and a case in
  `tests/test_wb_diff_stale_shadow.py`.
- The renderer's own pipelines: `tests/test_compute_own_turn.py` (new; fails with `RX_VK_OWN_COMPUTE_NOW=0` and with the turn taken
  in line) and a case in `tests/compute_gate_test.cpp`.
- The pacer: cases in `tests/present_pace_test.cpp` and, from the hand-over to the line, `tests/test_present_acquire_ahead.py` (three
  more broken variants, each fails).
- The preparation: five cases in `tests/test_prepare_stall.py`, four of them shown to fail without the fix.
- The other tests that read or compile the changed functions, by name, 82 with those above: all pass but the
  two under "Not checked". The ones that ask for g++ or gcc were run with clang.

## Not checked

- The game was not started and not built whole. Whether the frame drops go, and which cause the catch-ups have, is open.
- `tests/test_readback_wait_bounded.py` does not compile with this Windows toolchain (`setenv` in its own fixture) and three cases
  of `tests/test_parity_gates.py` fail (they want an Ocarina of Time save). Both are the same on main `21a8422`.
- #4586's case (a first start with empty shader caches), #4637's (a preparation over 300 s) and #4590's (a cap under the
  refresh) were not seen in a run.

## What to look for in a run

1. `vk: catch-ups by cause (600 presents)`, in the place and at the settings of the drops. WriteTexels should say few "calls
   held" of many calls; with `RX_VK_TEXELS_NO_WAIT=0` as many as before. Compare the catch-ups in `vk: the render thread`.
2. The same line's MapVirtual part: "of n that waited to learn what the GPU drew there m found a texture".
3. `vk: this thread was held ...`: which thread and which range.
4. Pictures the game writes with WriteTexels: the save list's thumbnails, the album, the map, item icons. A wrong or old one that
   is right with `RX_VK_TEXELS_NO_WAIT=0` is this branch's.
5. With a cap of 60 on a display over 60 Hz, V-Sync off: `present pacer:` should pace most frames at a held 60.

## Merge

Main took the first four commits already (`40088e7`, up to `7c202e1`). Left: `9246c4b`, `f33ab17`, `dbb79bd` and this page. A trial
merge (`git merge-tree`) has no conflict with main `30c0832` or with fix/atlas `0a64ae0`; the merged text was not compiled.

- `9246c4b`: `gpu/vk/vk_replay.cpp` `present_tagged`, `present_hand_off`, `pace_present`, `presenter_loop`, `replay_thread_main`, and a
  new field of `struct Job` (`signal_wait`), which fix/atlas changes too; `gpu/vk/present_pace.h` `due`.
- `f33ab17`: `gpu/vk/vk_draw.cpp` `JournalEntry::end`, `state_list_prepare`, `precompile_warm`; `gpu/vk/vk_main.cpp` `prepare_watchdog`;
  `gpu/vk/vk_progcache.cpp` `program_cache_load_some`, `program_cache_each`.
