# fix/lowbugs: eight small faults TotK Recomp and Longshot have mended (2027-01-01)

From [upstream-2027-01-01.md](upstream-2027-01-01.md), its section "First". T is TotK Recomp, L is Longshot. Each fix is a commit of its
own with its test; each test was run on the code before the fix too and failed there for the fault, except where this page says otherwise.

## The eight

| Fault | What was changed | Test without the game |
|---|---|---|
| **Tall screens** (16:10, 4:3). The button guides of the shop, the load list and the options stood too high (54 of 1080 lines at 16:10), and the shop's background did not reach the bottom. These layouts' roots are moved up to the top edge, so what belongs at the bottom edge has to go down twice the added height, and what fills the screen once. T 7edb503c | `host/totk_layout.c` `tall_edits` | `test_totk_layout` checks where each pane comes out on the screen at 16:10 and 4:3, and that the value at 16:9 is the game's |
| **A quick save cut off by closing the game.** Its copy is a thread of its own, which the process's end stopped. T f5170edd | `hos_totk_quicksave_finish` (`host/totk_quicksave.c`), called by `hos_close_finish` | `test_totk_quicksave_overlap` (the function is new, so the old code does not compile with it; one that returns at once fails), `test_windows_stop` (the order) |
| **Black holes in floors** on Intel's integrated GPUs with Mesa before 26.2.8, and 26.3.0 and 26.3.1: the driver drops whole draws, here the second of a soft ground material's two. T baf831da | `self_read::drops_draws` (`gpu/vk/self_read.h`): such a draw is recorded once there, and the log says so. `RX_VK_SELF_READ_DEPTH_FIRST=1` records it twice all the same | `test_self_read`, the versions and the GPUs |
| **Views of the scene's depth piled up** with Sharpness or a mod's screen effect on and no upscaler: one for each texture destroyed. L 6fccafb20 | `gpu/vk/vk_temporal.cpp` `temporal_scene_depth_view` frees the old ones | `test_async_safe_frees`, 10,000 frames |
| **A CPU read of a texture the GPU drew** gave the memory from before the drawing. L 8a543ac30, a part | `gpu/vk/vk_replay.cpp` `read_texels` has the texels written into memory first | `test_write_texels_no_wait` |
| **A hidden window on Wayland** may not have shown its picture again: after 100 ms without an image no acquire waited any more, and a driver that reads the compositor's messages only in one that may wait never saw the image come back. L 69e6e5e7d | `gpu/vk/unseen_acquire.h`: every 250 ms one acquire may wait for 5 ms | `test_unseen_acquire`, the present's own code on a model of such a driver |
| **Black or broken pixels from our ReShade presets** with Native HDR, where a pixel is no number or infinite. L 43531dcfb | `LongshotColor.fxh` | `test_reshade_hdr_guards`, the shader's text compiled as C++; `test_reshade_fx` compiles it with ReShade's compiler |
| **A drawn texture read or remapped in pieces** was right only in its first piece: a flush of a part took all of it off the list. L 8a543ac30, a part | `gpu/vk/flush_left.h`, `gpu/vk/vk_texture.cpp` `texture_flush_to_guest` | `test_flush_parts`, with eleven ways to get it wrong that each fail |

## How the close waits for a quick save

It waits at most 3 s, after the game's own file writes and before `hos_fs_hold_saves`, which lets no Commit start any more.

- While the copy runs: until it ends.
- While the game has not committed the autosave yet: until one second from the key. The game may have stopped, or hold the save back, and
  then the Commit never comes.
- When the Commit came and the game reads the pad no more (the copy used to begin with the next read of it): the close begins the copy.

Windows ending the session still gives the whole close 4 s.

## Why the write-back change is safe

It writes guest memory, so it was kept narrower than Longshot's.

- A texture goes into memory only in a range that is asked for (a remap, an invalidate, a ReadTexels), as before, and each byte of it at most
  once for a drawing. Before, a second flush could write the whole texture again.
- The pages the CPU wrote since the drawing keep the CPU's bytes, as before.
- The image stays the texture's content, as it did after a flush of a part, until all of it is in memory. A part that left out pages the CPU
  wrote, or that had no memory, never counts as in. This is the difference from Longshot: here a flush knows the CPU's writes by whole 4 KB pages
  only, and its own write of half a page looks like one later.
- Where two drawn textures lie over each other, the one drawn last now goes in last. The order was the cache's, which is no order.

What stays wrong: when a part ends inside a 4 KB page, the rest of that page may not go in with a later part. Before this change none of the
rest did.

## Checked

Built once with everything in (`abd04071d`), and run three times on Windows, RX 9070 XT:

- **Lookout Landing, 75 s** (`lb1`): about 5,900 draws a frame, 0 skipped, no FATAL, 60 fps, the picture is right. With
  `RX_VK_LOG_READ_TEXELS=1` the log has its 200 ReadTexels: none was of a texture the GPU drew. Over 400 write-backs for remaps and CPU
  reads, none of a part. So the two texture fixes changed nothing here: TotK may never need them.
- **16:10** (`HOS_ASPECT=1.6`, `lb2`, `lb3`): all 438 layout edits found the value the game ships, the new one of the shop's background too.
  The load list's button guide stands in the bar at the bottom edge. The shop and the options were not opened.

Every check that reads a changed file: 463, of which 455 passed. `test_frame_wait_bounds` and `test_pipeline_cache_save` ran into a time limit
beside two game builds and pass alone. The other six fail on main (`298ae6158`) in the same way when they are
started by name; a whole run of `run_all.py` skips them here, as they are for Linux or ask for a GPU: `test_bc_storage_views`,
`test_linux_driver_fault_guard`, `test_driver_env_choose`, `test_readback_wait_bounded`, `test_pipeline_tour`, `test_sandbox_linux`.

## Not checked

- Linux: nothing was built or run there. The hidden window on Wayland is checked on a model alone, and Longshot never saw the fault live either.
- An Intel integrated GPU with Mesa: no such PC here. The driver versions are TotK Recomp's.
- A quick save followed at once by closing, in the game.
- Native HDR with a ReShade preset, and Sharpness over a long play, in the game.
- A texture read in pieces, in the game: no place is known that does it.

## Left

- The shop and the options at 16:10 and 4:3, by eye.
- A log of a player with an Intel integrated GPU on Linux should have the line "this Mesa driver drops whole draws" with an old Mesa.
