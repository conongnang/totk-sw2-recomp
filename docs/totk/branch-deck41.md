# fix/deck41: the Steam Deck's frame rate and judder (issue 41)

Written 2027-01-01. **Not run on a Steam Deck**: everything below is from a desktop made to behave like one.

## What the reporter's log says

A Steam Deck OLED, v0.8.0, 1920x1080, V-Sync On, about 4,000 draws a frame: 19 to 25 fps, the GPU 21 ms and the replay 20 ms a frame, the frame about
42 ms: their sum. Half the presents came after more than 40 ms, the rest mostly after 18 to 30.

## Causes

1. **The Render resolution did nothing up to a 2560x1440 picture, on any card.** `totk.sceneLimit` only raised the game's 2560x1440 scene buffer, and the game
   draws the smaller of it and the picture. 33 % and 100 % of 1080p both drew 1920x1080 (pass trace), while the log's `totk: display` line named the smaller size.
   Auto too: the Deck drew 1920x1080, not the 1440x810 the log said. The dynamic resolution is held at 100 %, so nothing else lowered it.
2. **The CPU and the GPU took turns.** An integrated GPU had no buffer mirrors, and without them the render thread is off: the replay runs on the game's own
   thread, and TotK waits for the GPU's last frame before it goes on.

## Changes

- `host/totk_dynres.c`: a chosen share is the size drawn, smaller than the buffer too. Auto is the game's 3/4 on an integrated GPU. **On a discrete card Auto draws
  what it did** (the picture's size up to 2560x1440), though the menu and the log say 75 %: making that true would soften every player's default picture.
- `gpu/vk/device_policy.h` `mirrors`: on for the Steam Deck and what Steam runs as one, on RADV. `RX_VK_MIRROR=0` is the old way.

## Measured

RX 9070 XT, RADV 26.3.3, Ryzen 9 9950X3D held to 4 cores and 8 threads, `RX_VK_MIRROR=0` for the Deck's old path, 1080p, a save in Hyrule Field (3,800 draws),
one run each. "Slow GPU": amdgpu's minimum shader clock, which any process may ask for (`AMDGPU_CTX_OP_SET_STABLE_PSTATE`, state 2) and the driver takes back at its end.

| | Before | After |
|---|---|---|
| Normal clock, uncapped, mirrors alone (GPU 5.0 and replay 4.3 ms, the Deck's ratio) | 108.9 fps | 156.9 fps |
| Slow GPU, 33 %, the resolution fix alone | 57.0 fps, GPU 13.5 ms | 69.7 fps, GPU 9.9 ms |
| Slow GPU, V-Sync, 60 Hz, both | 57.1 fps; presents half under 15.5 ms, half 22 to 30 | 60.0 fps; 300 of 300 at 15.5 to 17.8 ms |
| Slow GPU, V-Sync, 120 Hz and cap, both | 56.7 fps; the same halves | 78.9 fps; none over 22 ms |

The resolution fix alone reached 60 fps and kept the judder, so both are needed. `RX_VK_TOTK_FRAME_AHEAD=1` beside the mirrors: 162.2 against 156.9 fps. Left off.

## The CPU at Lookout Landing, where the reporter's video is

- **The video, and the same here.** The user saw v0.8.0's camera pan judder "exactly like the video". It is pacing, not the picture: in pictures of every third
  frame no brightness spike and no step backwards, but v0.8.0's pan steps 6, 25, 6, 25, 7, 36 pixels (14 of 109 not at all) where the new build's are even.
- **Where the time goes** (`HOS_PROFILE`, `HOS_CHAIN`; 4,600 draws). With the mirrors on, 5.9 of a frame's 6.5 ms on the critical path are the game's own
  threads, a flat profile. The render thread's 5.3 ms run beside them. Spin waits: under 1 % of the CPU.
- **The game's code had no profile.** `assets/profiles/guest.profile.xz` was Ocarina of Time's, so every unit was built at -O1 with no branch weights. TotK's own
  ([recorded](../../assets/profiles/README.md)) gives 107 hot units at -O2.
- **The per-draw timers** (`ProfScopeHot`) looked up their thread-local twice each, a call into the dynamic linker on Linux: 8 % of the render thread's samples.
  Now once. In frame rate the gain is within the noise.
- `RX_VK_DRAW_AHEAD=1` on 4 cores: the replay 5.3 to 4.1 ms, the frame rate no better (145.6 against 149.4 fps, one run each). Left off.

| Lookout Landing, 4 cores, 8 threads | Before | After |
|---|---|---|
| Uncapped, three runs each, the profile and the timers (both with the two fixes above) | 148.4 fps, game threads 2.87 cores | 154.2 fps, 2.59 cores |
| Slow GPU, V-Sync 60 Hz, turning the camera, one run each: v0.8.0 against everything | 51.7 fps, 99th percentile 37.9 ms, worst 87 | 59.9 fps, 20.3 ms, worst 28 |

The renderer's play profile was Ocarina of Time's too. TotK's own takes its threads from 70.0 to 65.4 million instructions a frame.

## Below the Steam Deck

Two cores and four threads of the same processor, and instructions a frame of the game's own process (perf events, held to 60 fps), which
another program running beside it does not disturb.

| Lookout Landing, uncapped, 2 cores and 4 threads, two runs each in the order 1 2 3 3 2 1 | Frames a second | Replay, ms a frame |
|---|---|---|
| 1. v0.8.0 | 99.2, 98.6 | 6.1 |
| 2. This branch (without the render thread: two cores) | 112.4, 114.0 | 5.4 |
| 3. And Draw distance and Shadow distance at 50 % | 119.8, 119.8 | 4.9 |

- **Draw distance 70 % and 50 %** are new choices (`host/totk_distance.c`): the drawn radius alone is made shorter, so the actors and their collision
  stay. With Shadow distance at 50 % as well: Lookout Landing 128.4 -> 120.9 million instructions a frame and 4,632 -> 4,059 draws, Kakariko
  91.3 -> 86.6 and 2,055 -> 1,763. Nothing was seen missing in pictures of the two places, standing. Off by default. Not looked at: an open view, in motion.
- **What the game's threads wait for**: 94 million cycles for 63 million instructions. The instruction cache misses 1.6 million times a frame: a flat
  profile over much code. Page walks for code are 24,000 a frame, under 1 % of the time, so huge pages for the code were not built.
- **Ruled out**: `-mtls-dialect=gnu2` for the renderer's 1,379 `__tls_get_addr` calls (2.6 % of the render thread). glibc's lazy path for it did not save the
  vector registers (bug 31372, fixed in 2.40), and players have older ones.
- The render thread on two cores gives no frame rate (87.6 and 85.7 against 88.2 and 87.5 fps, with another game running): all the CPU is in use there.
  It is on all the same, for the picture (the next section).

## Stalls and spins at Lookout Landing

Sampled by cycles and not by instructions, which shows where the processor waits. 4 cores and 8 threads, held to 60 fps, 4,600 draws.

- **The wait before a sleep**: on Linux the processors are not counted (`process_threads`), so every thread spun 20 us before it slept, 12 % of the game threads'
  cycles. The threads off the frame's path now spin 5 us there, as on Windows with more than 6 processors (`short_spin_others`). No spin at all cost 1 to 2 % of the
  frame rate on 4 cores.
- **Small writes read straight back as wide ones**, which the processor waits for: the draw's dynamic state (now compared in place, copied only when it changed),
  the vertex streams (only the ones that changed are looked at and bound), a descriptor's write, the buffer compare, and the one-channel voices of the audio mixer.
- **A thread's priority** is read without the lock of the virtual cores.

| Before (63e4802) and after, two runs each way round | Before | After |
|---|---|---|
| Million cycles a frame, the whole process | 160.1, 168.8 | 150.9, 156.2 |
| The game's threads | 107.9, 116.0 | 99.8, 103.3 |
| The renderer's | 52.2, 52.8 | 51.1, 52.9 |
| The renderer's, million instructions | 65.4, 65.3 | 63.4, 63.7 |
| Uncapped on 2 cores and 4 threads, frames a second | 98.0, 99.1 | 101.8, 101.2 |

The renderer's own part is small: 1.4 and 3.7 % of its cycles with both sides built without a profile, about the noise with one.

- **Left: the decals' passes.** About 250 of a frame's 380 passes are one draw each: a decal marks its pixels in the stencil, then another draw reads the depth and writes the
  G-buffer that the next one reads. The pass must end in between as it is drawn now; the barriers alone are 0.7 of 9.5 ms at the card's lowest clock. A barrier inside the pass
  (`VK_KHR_dynamic_rendering_local_read`) could save them on a weak GPU. Not tried: it is the ground of issue 21.
- **Left**: half of the game threads' time is the game's own code, flat (the hottest function 3.8 %); the C library's locks are 4 % of the render thread.

## Crackling sound with the processor all taken

The user, on the low-end PC made of this one: the sound is weird. The sound card's turns came every 10 ms and were missed, so a tenth of the sound was dropped in 5 ms
pieces. The main output now asks for 21 ms at a time on Linux (`waveOutOpen`, host/posix/win32_posix.c), 11 ms later than before: over about a minute at one core's time, 24 fps,
4,915 ms dropped before, 55 and 75 after. The log says when more than 100 ms were dropped. Measured one setting at a time: two games on one sound card share the smaller size.
The mixer's own change of 2027-01-01 gives the same samples as before (160,000 random blocks), and the shorter spin made no difference. At full speed (144 fps) nothing was
dropped before either, so a fault heard there is another one.

## Link jumping back and forth on slow frames

The user, playing a low-end PC made of this one: a bounce "like high ping", and Link gone for a frame in a fall. He is not gone: the user saw
that he is moved along his way. Against the camera he is a step of the game further on; in a free fall at 60 m/s that is out of the picture.

- **Cause.** TotK submits and presents a frame whose work waits for an event, writes the last of its data, then signals the event from the CPU.
  The serial replay (no render thread) makes the present push that work past its wait, so it reads the data from before. On a slow PC the signal
  sometimes comes first, and the work reads the data from after. Each change between the two is a jump. The render thread holds the present until the signal.
  Link's place went with the order of signal and submit in nearly every frame looked at (a trace of them, since taken out, beside `HOS_TOTK_MOTION_TRACE`).
- **Fix.** Auto has the render thread from 2 cores (`kAutoCores`, 4 before). v0.8.0 has the fault on a Deck as well: without mirrors it had no render
  thread at any count. Whether it is the judder in the reporter's video is not known.

| Link falling under the glider, the last 500 pictures, jumps of 3 pixels or more at 480x270 | Jumps | Frames a second |
|---|---|---|
| 2 cores held to one core's time, the serial replay | 48 | 38.2 |
| The same, the render thread | 0 | 38.3 |
| 4 cores held to one core's time, v0.8.0 as a Deck ran it (no mirrors, no render thread) | 30 | 35.6 |
| The same, this branch | 0 | 40.7 |
| 8 cores, not held (60 fps) | 0 | 60.0 |

- Running sideways at Lookout Landing (4 slowed cores, 22 to 25 fps) a tracker counted 26 jumps out and back in v0.8.0 and 6 here. It is a rough count: the
  two of the 6 that were looked at are Link's arms and legs, no jump.
- **Left: the stamina wheel** is 4 to 6 pixels off for a single frame, 1 to 6 times in 500, on slow frames only, with the render thread and without. Cause not
  found; no order of events goes with it.
- **Left: PCs without buffer mirrors** (integrated GPUs other than a handheld's on RADV) still have the serial replay, and so the fault. So does Threaded rendering Off.
- **Ruled out**: occlusion counts, late readbacks, the measured frame step, the virtual cores, and the game's controller going between 1 and 2 vsyncs (each
  turned off or held: he still jumped).
- **Tried and taken out**: a period that follows what the PC holds, for the pacing and the step. Pictures hardly more even (8.6 against 9.1 ms from one
  interval to the next) for 36.2 against 41.1 fps.

## Not known

- The gain on a Deck. Here the mirrors are in the card's own memory, which also saves the GPU reads over PCIe (5.0 to 3.9 ms); a Deck has one memory, so it gains
  only the overlap and pays for the copies. Its CPU is also about five times slower a draw than this one.
- The mirrors take up to 1,700 MB of a 6 GB Deck's memory; the reporter's game used 2.0 of 5.2 GB.
- Auto's 3/4 on an integrated GPU was tried as the 75 % row, and as Auto by the test alone.

To ask the reporter: the new build's log, and one with `RX_VK_MIRROR=0`.
