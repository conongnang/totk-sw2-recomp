# fix/slow42: the game no longer gets slower the longer it is played (issue 42)

Written 2027-01-02, from main `def0ae8ac`. Merged the same day.

## What the report says

v0.8.0, an RTX 2070 SUPER, a Core i7-10700K: 60 fps at first, 45 to 55 after 15 to 20 minutes, until the game is started again. Its frame trace names the
place: `texture_frame()` takes 1.8 ms at the start and 8.5 at the end, 32.6 at each tenth present, and goes with the number of textures (5,300, then 15,000).

## The cause

The texture table holds every texture met since the start, and within the texture budget (4.6 GB there, 11 GB here) next to nothing leaves it. In the log of a long
session here it grew from 3,456 to 12,586, while the GPU had drawn a few hundred of them. Three things in `gpu/vk/vk_texture.cpp` went through all of it:

1. **The eviction's pass, at every tenth present.** It put every texture in order, each comparison reading two textures from memory, and looked at each. The order says
   what goes first when the budget is exceeded. Within it each texture goes or stays for itself.
2. **Taking a texture out of the table.** The table was walked until all that go were found, at each present where a dead render target goes.
3. **Who drew over a texture** (`drawn_others`), asked while a small texture the GPU drew waits to be written into memory.

## The change

- Within the budget the pass looks at every texture the GPU ever wrote (a list, `gpu_textures`), as often as before, and at a twelfth of the others. Nothing is put in order.
- Over the budget it still orders all of them, by values read once.
- A texture is found in the table by its key (`table_forget`).
- `drawn_others` goes through `gpu_textures`.

**What goes still goes**: a dead target within three presents, a target drawn over by another size after 120, as before. Only a texture from memory whose storage a target took
may stay up to 120 presents longer. The over-budget order is the same.

## Measured

Lookout Landing, 1280x720 at a third of it, a Ryzen 9 9950X3D held to 4 cores and 8 threads, an RX 9070 XT, the last 14 s of a start (`RX_VK_FRAME_TRACE`). "Long session":
10,000 inert textures put into the table of both builds by a test aid that is not in the branch, scattered in memory, so about 14,700.

| | Before | After |
|---|---|---|
| `texture_frame`, each tenth present, after the load (4,700 textures), two runs | 0.92, 0.94 ms | 0.34, 0.33 ms |
| The same, a long session, two runs | 3.40, 3.30 ms | 0.57, 0.56 ms |
| The same, Link running and the camera turning | 3.78 ms | 0.68 ms |
| The presents between, running: the slowest 1 % | 1.44 ms | 0.39 ms |
| Frames a second, a long session, two runs | 149.6, 132.1 | 152.4, 157.8 |
| 1 % low, the same | 92.2, 94.4 | 112.3, 115.4 |
| Running: frames a second, 1 % low | 179.2, 91.3 | 186.3, 105.7 |

The reporter's processor took about ten times as long over the same pass (32 ms), so there the gain is larger by as much. What takes the presents between there from 1.5 to 5.9 ms was not
shown to be this alone: here it is the walk for what goes.

## Checks

- `tests/test_texture_table_walks.py`, new, committed before the fix, where it fails: 15,000 textures and a dead target at each of 1,200 presents. Entries of the table walked a present: 2,877
  (clang) to 5,130 (g++) before, 125 after, and what has to go goes in time.
- `test_dead_targets_sweep`, `test_target_retention` and `test_readback_timeout_reuse` read the same code and were brought in line.

## Left

- Every 600th present the log's own lines count the whole table, twice. Their sort of all textures by size, for the eight largest, is gone; the counting is left
  (up to 2.8 ms here with both).
- On a card that is over its budget, or whose textures went to system memory (`textures_return`), every texture is still looked at at each tenth present. Such cards hold fewer.
- Not run: the reporter's card, and a real session of 20 minutes.
