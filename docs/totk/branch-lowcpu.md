# fix/lowcpu: less processor time a frame for PCs with 2 to 4 weak cores

Written 2027-01-01, from main `298ae6158`. The same frame is drawn: nothing is left out, drawn less often or shown older than before.

Measured with `scripts/totk_lowend.ps1`: the test save at Lookout Landing, standing still, about 5,500 draws, 1280x720 at a third of it, V-Sync off, a
Ryzen 9 9950X3D held to 2 cores and 4 threads, or 4 and 8, an RX 9070 XT. These cores are several times faster than a weak PC's, so the
numbers compare two builds and do not say what such a PC reaches. "ms" is the processor time a frame takes, all threads together. Only rounds of one
call are compared: from one hour to the next the same build differed by 1.5 ms.

## The result

Main `081c1f21e` (with fix/lowbugs, which this branch does not have yet) against this branch, 3 runs each, the sides in turn. No run of the branch was as
slow, or took as much processor time, as any of main's:

| | Main | Branch |
|---|---|---|
| 2 cores: ms a frame | 29.5, 29.4, 28.9 | 27.4, 27.1, 28.1 (-5.8 %) |
| 2 cores: frames a second | 118.1, 119.0, 119.7 | 127.1, 120.5, 125.3 (+4.5 %) |
| 2 cores: 1 % low | 75.6, 85.2, 87.2 | 95.2, 93.5, 90.2 (+12 %) |
| 4 cores: ms a frame | 30.8, 30.6, 30.0 | 27.2, 28.1, 28.0 (-8.8 %) |
| 4 cores: frames a second | 144.9, 146.7, 147.4 | 153.0, 152.0, 151.9 (+4.1 %) |
| 4 cores: 1 % low | 106.3, 105.1, 115.0 | 115.1, 116.9, 117.0 (+7 %) |

## What was changed

| Commit's subject | What it does | Measured alone |
|---|---|---|
| A submission's later parts end at a pass's end | 11 of a frame's 15 command buffers were cut at 512 draws inside a render pass: its targets written out and read in again, two barriers and a submit more. Now 11 a frame, cut where the game ends its pass, at 1,024 draws at the latest (**changed since, see below**). `RX_VK_PART_LATE_PASS_END` | 2 cores: 27.7, 27.3 ms; off: 28.5, 28.4 |
| A big recording becomes its handle in place (Longshot 14fe34c59) | 2.5 MB a frame are no longer copied. `HOS_NVN_REC_HANDOVER` | 2 cores: 27.7, 27.3 ms; off: 28.2 and about 28.2 |
| No copy helpers on 8 processors or fewer | The count went by the PC's processors, not by those the game may use. `RX_VK_CAPTURE_THREADS` | Better than two helpers in each of 3 rounds at 2 cores and at 4, but the ranges overlap: 144, 154, 152 against 140, 142, 151 fps at 4 cores |
| No spin off the frame's path on 4 processors or fewer (Windows) | `HOS_SPIN_OTHER_US` | 2 cores: 28.0, 28.1, 28.3 ms; before: 28.4, 28.7, 30.0. The frame rate is the same |
| The copies wait in order; the replay asked once a push (9bdc5260f) | Less done under the recordings' lock | Not apart: within the noise |
| The closed menu's rows looked through four times a second | 1.4 % of the game's main thread, on the frame's path | By the sampler alone |
| No scan for mesh draws, a texture's hot fields together, one copy of the targets less | About 3 % of the replay thread | By the sampler alone |
| `malloc_trim` only when memory is needed (Linux, f25553b0d) | Waits for a loading screen unless a reserve is near or the process grew by 512 MB. `RX_VK_TRIM_PRESSURE_ONLY` | **Not run on Linux.** Its rule has a game-free test; its code was cut out and run here against stand-ins for glibc's calls |

**The parts were too long, found with everything merged (2027-01-02).** On 4 cores the game fell for half a second to eleven seconds at a time into 7.5 ms a frame in place of 6.4:
nothing took longer, its main thread waited 1.1 ms more for the GPU, which got its work later. The later parts now look for the pass's end from 320 draws on and are cut at 640 at the latest.
One run each of 60 s, the same build:

| 4 cores | Frames a second | 1 % low | 99th percentile | Of the time in the slow rhythm |
|---|---|---|---|---|
| From 512, at 1,024 at the latest | 146.5 | 107 | 8.63 ms | 33 % (2 to 55 % in six runs of 20 s) |
| **From 320, at 640 at the latest**, two runs | 156.1, 156.4 | 118, 120 | 7.42, 7.45 ms | 2, 2 % |
| From 384, at 512 at the latest | 152.9 | 117 | 7.54 ms | 1 % |
| The old way, at 512 wherever it is | 152.2 | 118 | 7.69 ms | 1 % |

On 2 cores the three are alike (121.4, 123.6 and 122.3 frames a second for the new, the one before and the old way, 1 % low 94, 94 and 93). To see such a rhythm: `frames.csv` in quarters of a second; the mean
of 20 s hides it.

And two with nothing to show but in the samples, both after 9bdc5260f:

- **The recordings in 64 parts, each with its own lock, and a lock a size for the block pool.** Sampled at 2 cores, the threads that record were found asleep at
  AddControlMemory's lock 106 times in 27 s before and 2 times after, at EndRecording's 17 times and never. The processor time a frame is the same within the noise.
  A thread holds one part's lock at a time and takes the live set's and the pool's inside it, never the other way round.
- **A command buffer starts with the size it needed last time**, and two counters for a log line are no longer shared by every thread at each of 2,500 calls a frame.

This fork's own `GetCommandMemoryUsed` accounting is as it was (`tests/test_nvn_call_memory.py`).

## The called recordings' sizes, and calls by reference

Counted over a whole run of about 10,000 frames:

| Bytes of a recording | up to 1 KB | 1 to 16 KB | over 16 KB |
|---|---|---|---|
| Called: count | 24.8 million | 0.3 million | 0.1 million |
| Called: bytes | 4.1 GB | 1.7 GB | 14.1 GB |
| Ended: bytes | 0.06 GB | 1.7 GB | 23.6 GB |

So 79 % of the bytes that calls copy are in recordings over 1 KB, and calls by reference would have something to save: 1.6 MB a frame. **Not done.** Upstream
puts each submission together on the replay's thread instead, and here that thread is the one that is full (over 90 % of a core at 2 cores), so the work would
move from threads with room to the one without. It is also the part whose lifetimes are hardest to prove.

## What gained nothing

- **Smaller parts for the copy helpers** (`copy_split` in 9bdc5260f): at 2 cores 30.4, 30.6 and 28.7 ms against 30.0, 29.4 and 29.0 with one part a helper; at 4 cores
  no difference. Taken out. Upstream's short spin at its end was not tried: it takes the lock 64 times.
- **Longer parts still** (`RX_VK_PART_MAX=1024`): 28.9, 29.1, 29.1 against 29.0, 29.1, 27.5 ms.
- **Not writing the grass cut map back while it is unchanged** (the same in 99 % of the frames): 0.14 to 0.11 ms a frame by its own timer, as most of its time is reading what the GPU
  wrote. Taken out.
- **No core kept for the replay at 4 cores** (`HOS_RESERVE_CORE=0`): 144 against 154 fps in each of 3 rounds. It stays.

## What is left

- **The replay thread is the limit**: 94 % of a core at 2 cores, a flat profile (the hottest spot 0.8 %), already worked over by fix/deck41. The driver's own part on the recorder
  thread is 30 % of a core for 19,000 calls a frame, 3.5 a draw; no kind of call among them is needless at a glance.
- **The game's own code** is more than half of its threads' time. Of the host's code there the largest left are the mutexes (about 4 %), the wakes of sleeping threads (4 %) and
  the called recordings' copies (2 %).
- `capture_helpers` in `gpu/vk/device_policy.h` still says 2 helpers in the log's policy line for 8 processors or fewer. It only logs; fix/lowgpu had the file.
- To see on a real weak PC: all of it.

## Checks

- Every check passes but `tests/test_lifter.py`, whose menu test fails the same way without this branch and passes with main's `b0d8da33c`. Skipped here: 57.
- Last run, 75 s, held to 60 fps on all cores: 60.0 fps, 5,551 draws, 0 skipped, no fatal, the picture looked at, the live recordings level at 37,751. All runs stood still at Lookout Landing:
  nothing was measured or looked at in motion, in another place, or without buffer mirrors.
