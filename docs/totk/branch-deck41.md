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

**Next for the CPU**: the renderer's play profile (`longshot_vk.profdata.xz`) is Ocarina of Time's too. Recording it on TotK needs an `llvm-profdata` of LLVM 23.

## Not known

- The gain on a Deck. Here the mirrors are in the card's own memory, which also saves the GPU reads over PCIe (5.0 to 3.9 ms); a Deck has one memory, so it gains
  only the overlap and pays for the copies. Its CPU is also about five times slower a draw than this one.
- The mirrors take up to 1,700 MB of a 6 GB Deck's memory; the reporter's game used 2.0 of 5.2 GB.
- Auto's 3/4 on an integrated GPU was tried as the 75 % row, and as Auto by the test alone.

To ask the reporter: the new build's log, and one with `RX_VK_MIRROR=0`.
