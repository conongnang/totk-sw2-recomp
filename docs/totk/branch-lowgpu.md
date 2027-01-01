# fix/lowgpu: integrated GPUs

Written 2027-01-01. **Nothing here was run on an integrated GPU**: this PC has an RX 9070 XT (Windows, 26.11.2). `RX_VK_TEST_INTEGRATED=1`, new,
makes the renderer take the card for one: its policy, budgets and Auto (this PC). Its memory and its speed stay the card's.

## The render thread on every integrated GPU

Auto left it off where the buffer pools have no mirrors: every integrated GPU but the Steam Deck's (Intel UHD and Iris Xe, AMD Vega, 680M, 780M).

**Why it was thought to need them.** Without mirrors the GPU reads the game's own memory when it gets to the work, later still behind a render
thread. Ocarina of Time writes over such memory without waiting (Longshot's white forest on Intel). Mirrors are filled from a copy taken at the submit.

**TotK does the same.** An earlier state of this page, and the message of 489804ce2, said that it does not. That was seen on a fast GPU, which reads
everything before the game writes again. `RX_VK_TEST_SLOW_GPU=80` (36 ms of GPU work a frame) showed a cliff and towers in the sky for single pictures.

### The cause

Every in-place range was copied as recorded and compared every 3 ms while the GPU was still busy (a test build, `work/watch-hook.patch`, not in the branch).

- **Which memory**: uniform buffers. In 4 of some 500 frames (the log was full then), 225 to 745 of them were written over at once, most 3 ms after the recording: 0x30, 0x90 or
  0xa0 bytes each, 256 bytes apart, between 0x1060400000 and 0x1060a8ffff. Those are the sizes of one and of three 3x4 matrices, so most likely the objects'
  places. In the other frames a handful or none.
- **Who**: the game's own threads. Which one was not caught. TotK Recomp found the same in 1.2.1 and names the function (`vk_usnap.c`).
- **No signal of ours is early.** The main thread waits each frame, without a time limit, for the fence of the frame before, and the log of these waits
  (`HOS_NVN_SYNC_LOG`) has each one end with the GPU's own timeline. The game waits for nothing before it writes these ranges.
- **Not the frame limit**: `HOS_FPS_MAX=60` shows it too. The game ran at 31 frames a second in all of these runs; 30 was not run.

Two storage buffers (the tiled lights, 32 and 128 KB) are written over in nearly every frame as well, and so are single records of the particles' buffers.

### The change

1. **Copied as submitted** where the pools have no mirrors: every uniform range (`ub_snapshot`, until now Intel's alone) and every storage buffer up to 256 KB that a draw
   or dispatch only reads (`storage_snapshot`, new). Ranges the GPU wrote stay in place. Back: `RX_VK_UB_SNAPSHOT=0`, which has the fault again.
2. **The frame held for the game's signal.** After 50 ms the render thread drew a frame without waiting for the game's signal that its data is complete. TotK signals only after the GPU
   has finished the frame before, so under 20 frames a second that came too soon. It now waits while the game waits for the GPU, as the serial replay does
   (`hold_gpu.h`, 1 s at most). **This goes for cards with mirrors and for the Steam Deck too.** At 16 frames a second the strongest jump between pictures went from 96 to 12 (with mirrors, before: 93), one run each.
   By eye the whole view steps out of line for a picture then, no single object.
3. **No wait for late pages** (`RX_VK_LATE_DEFER`, now on with the render thread where there are no mirrors). One capture a frame waited for the GPU to finish the whole frame before:
   22 of the render thread's 31 ms behind the slow GPU. Nothing on the GPU reads that copy there.

Not copied: **vertex and index buffers**. The particles' buffers, read as vertices, get one new record of 0x50 bytes at a time while the GPU may read them. Nothing wrong was seen from it.

### The proof

`RX_VK_TEST_INTEGRATED=1`, 4 cores, 22 s of Link running left and right, every picture kept at 320x180 (`RX_VK_FRAMELOG`). The 15 pictures a run that differ
most from both neighbours were looked at, each between its neighbours.

| | Runs | Looked at | An object out of place |
|---|---|---|---|
| `RX_VK_TEST_SLOW_GPU=40` (about 55 frames a second) | 3 | 45 | 0 |
| `RX_VK_TEST_SLOW_GPU=80` (about 33) | 3 | 45 | 0 |
| The same build at 80, `RX_VK_UB_SNAPSHOT=0` | 1 | 6 | 1: the cliff in the sky, the strongest |

What is left among the strongest is Link close to the camera and fading, and posts passing by. Six more runs of the build before, without the third change, were clean too.

### Speed

Lookout Landing, 1280x720, a third of the picture, the card taken for an integrated GPU, two rounds each:

| | Frames a second | 1 % low | Processor, ms a frame |
|---|---|---|---|
| 4 cores, old way (serial, in place) | 94.4, 92.2 | 61.2, 57.1 | 29.5, 29.7 |
| **4 cores, now** | 111.1, 117.2 | 89.1, 94.5 | 31.8, 30.9 |
| 4 cores, mirrors | 143.3, 146.1 | 110.1, 117.9 | 29.2, 29.2 |
| 4 cores, 10 ms of GPU work (`SLOW_GPU=20`), old way | 72.2, 72.2 | 52.2, 53.8 | 30.4, 30.5 |
| **The same, now** | 99.7, 99.9 | 91.1, 91.4 | 32.1, 32.4 |
| The same, mirrors (another set) | 105.5, 105.4 | 92.0, 92.5 | 30.2, 31.8 |
| 2 cores, old way | 83.2, 82.1 | 49.4, 49.8 | 29.2, 29.7 |
| **2 cores, now** | 98.8, 99.1 | 76.4, 78.9 | 31.3, 31.2 |

The process's own memory, 4 cores: 9.8 GB the old way, 9.7 now, 10.4 with mirrors; with `SLOW_GPU=80` 10.4, 10.2 and 10.9.


- The copies cost 1.7 ms a frame of the render thread (148 frames a second without them, 119 with, in a set of their own). That is the price of reading some 5,000 small ranges a frame.
  Sharing one copy per 4 KB page, and pushing only changed bindings, gained nothing and is not in the branch.
- Where the GPU is the limit, which is what an integrated GPU is, little of that is seen: 5 % behind mirrors at 10 ms of GPU work.
- The third change alone, at 10 ms: 94.7 and 94.2 frames a second without it, 99.2 and 99.3 with it.

**Link jumping back and forth.** Every picture shown in 8 s of Link running left and right (`RX_VK_FRAMELOG`, 320x180). Counted: pictures in which two
or more blocks of 10x10 pixels differ from both neighbours by far more than the neighbours do from each other.

| Out of line and back, in 1,000 pictures | Before | Now | With mirrors |
|---|---|---|---|
| 2 cores, a third of the picture | 611 | 3 | 4 |
| 4 cores, 4K | 521 | 1 | 0 |
| 2 cores, Intel's two rules on (`RX_VK_UB_SNAPSHOT=1 RX_VK_SPLIT_UBFLUSH=0`) | 699 | 7 | |

The built default by itself: 2. Mirrors held to 64 MB, most pools in place: 3. In none of these runs with the render thread did a picture change in 20 blocks or more. All of this table was made before the copies, on a fast GPU.

**Why not mirrors.** They are faster (the table), but take 380 MB here and up to 725 MB in 400 older runs of this fork, out of the PC's own RAM: the process's own memory was
0.5 to 0.7 GB more with them. **A PC with 8 GB** could not be tried. This way asks nothing more of it than the old way did, which is why no RAM limit is needed. AMD's Windows driver has
also stopped the whole system with them on an RX 580 (`mirror_small`), whose kind the Vega GPUs are. `buffer_mirrors=On` has them.

## Fragment shaders at 64 lanes on the Steam Deck's kind of GPU

Longshot 4f5f39eda. On for RADV with RDNA 2 alone. There a program of more than 27,000 words or 620 phis keeps its 32 lanes. What was prepared under one
choice is not taken for the other's (`warmed_stamp`, the marker of a whole warm), **so the first start after the update builds the pipelines again**.
`RX_VK_FRAGMENT_PIN=all` is the old way.

Measured here only that it does no harm: GPU 3.2 ms a frame with all held and 3.2 with the lanes free, both rounds (1920x1080, 100 %). **No gain on
this card, at this place.** The pictures were compared in branch-ground21.md. The limits are not on here: they are RADV's.

## The passes of one draw: no gain, taken out

1920x1080, 100 %, Lookout Landing, `RX_VK_PASS_TIMING=1`: 530 passes a frame, and 356 of them go on with the targets of the one before. They are the ground's pieces and the
decals, each reading the G-buffer that the one before wrote.

| | Passes | GPU, ms a frame |
|---|---|---|
| As now | 529 | 3.2 |
| One pass, every barrier recorded inside it | 172 | 3.2 |
| One pass, a barrier only where the next draw samples what was written: 351 of the 356 | 172 | 3.2 |
| One pass, no barrier (a test: the picture can be wrong) | 172 | 2.7 |

- **A barrier inside the pass (`VK_KHR_dynamic_rendering_local_read`) gains nothing**: starting a pass costs this GPU nearly nothing, waiting for the draw before costs all of
  it. No gain in frame rate or processor time either. The code is not in the branch.
- The barriers are worth 0.5 of 3.2 ms (16 %) at most, and nearly all are needed as the draws come.
- Comparing pictures of one run with the switch flipped every 3 s said nothing: the clouds and the light move more than that (random halves of one side differ by
  1.4 to 13 of 255). A proof needs the same frame replayed (`RX_VK_BENCH` has the replay, not the picture).

## Not done

- **The presets** were to lower Draw distance, Shadow distance and Shadow resolution in Minimum. Dropped by the user's decision: no preset lowers the picture by itself. The
  three rows together, at 50 %, 50 % and 1024, gave 157 against 146 frames a second on 4 cores and 123 against 110 on 2, and **they change the
  picture**. They were not measured apart.

## Left

1. **A run on a real one**, Intel on Windows first: the log, and whether Link still jumps. If an object is out of place for single frames: `RX_VK_MIRROR=1`.
2. **Mirrors for the uniform buffers' pools alone**: the speed of mirrors for less RAM. How large those pools are was not counted.
3. **Fewer barriers**: Longshot e66bad8f9 leaves one out when the draw's box on the screen touches none of the pass's earlier ones. About 1,000 lines without its tests. It
   trusts boxes only where pools have mirrors. The ground's pieces lie side by side, so how many boxes are apart must be counted first. At most the 16 %.
