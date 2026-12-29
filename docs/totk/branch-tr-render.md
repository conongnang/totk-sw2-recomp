# fix/tr-render: TotK Recomp's renderer fixes since dec303ba (2026-12-27)

TotK Recomp `dec303ba..dfe9f1b6` (origin/dev), the 35 commits that touch `runtime/vk*`, `runtime/nvn*`, `runtime/gfx*` or
`recomp`, and three more the task named. Nothing here was seen in the game: no run was made, and the whole game was not built. No
speed is claimed for anything below.

## Taken

**1. A clear of a whole target at a pass's start is that target's load op, colour as well as depth** (1ecbe0e5's idea, this
renderer's own code; `gpu/vk/vk_draw.cpp` `begin_pass`, `pass_commit`, `clear_color_target`, `clear_depth_stencil`). The pass
loaded what the target held and then cleared it with vkCmdClearAttachments. Now vkCmdBeginRendering waits for the pass's first
command that is not such a clear. A depth clear that came first was a load op already. Switch: `RX_VK_LOAD_OP_CLEAR=0`, as
before; HOS_AB may flip it.

**2. A recording the driver could not begin or end stops the run** (34ad0c3b's idea; `gpu/vk/vk_replay.cpp` `record_check`). Its
result was not looked at, and the broken command buffer was submitted. A failed end of an upload chunk stays as it was: logged,
its uploads lost. Switch: `RX_VK_RECORD_CHECK=0`, only logged.

**3. A test, off by default: TotK a frame ahead of the GPU** (the rule of TotK Recomp's `TOTK_SYNC_AHEAD`; `frame_ahead_wait` in
`gpu/vk/vk_replay.cpp`, asked by `nvnSyncWait` in `host/nvn_native.c` at TotK's frame wait alone, return address `0x806ce08c`).
See the next section. Switch: `RX_VK_TOTK_FRAME_AHEAD=1` turns it on; `HOS_AB=RX_VK_TOTK_FRAME_AHEAD=1` alternates it in one run.

## Where this fork makes the game wait and TotK Recomp does not

Read from both sources, not measured. TotK Recomp's paths are of `dfe9f1b6`.

| | Here | TotK Recomp |
|---|---|---|
| **The frame wait** | `nvnSyncWait` (`host/nvn_native.c:1305`) at `0x806ce08c` waits in `wait_inner` (`vk_replay.cpp:3845`) until the GPU has done the frame presented last. The GPU then has nothing to do until the next frame's first part is recorded | waits for the frame before that one (`runtime/nvn_api_core.c:505-660`, `SYNC_AHEAD` 1 in `runtime/cfg.c:919`), once its replay has recorded the asked frame |
| **CPU reads of a texture the GPU drew** | `invalidate` (`vk_replay.cpp:4594`, the wait at 4867) waits for every job handed over, then `texture_flush_to_guest` (`vk_texture.cpp:7042`) submits a copy a texture and waits for its fence (`readback_submit_wait`) | small targets the game reads back are copied in the frame's own submission (`vk_texture_eager_record`, `runtime/vk_texture.c:2828`, `WB_EAGER` 1), so the write-back only copies memory |
| **nvnTextureWriteTexels, ReadTexels** | `write_texels` and `read_texels` (`vk_replay.cpp:8483`, `8437`) call `finish()`: the render thread's queue and then all GPU work. WriteTexels is mended on fix/ls-stalls (3809cd6, Longshot's 98f6c3fdf) | `vk_be_write_texels` (`runtime/vk_backend.c:973`) drains the replay and the present, not the GPU; ReadTexels (`:913`) copies on the same queue and waits for that copy, about the same as here |
| **A virtual pool mapped again** | `vmap_changing` (`vk_replay.cpp:8459`, from `nvn_native.c:402` and `482`) waits for every job handed over | a pool's end waits for its newest reader, or a queue marker outside the queue lock (`runtime/vk_memory.c:415-470`) |
| **The present** | `enqueue` (`vk_replay.cpp:9668`): the presenting thread waits while the present before is not replayed | one present slot: about the same |
| **The queue's lock** | `dev.present_mu` over each vkQueueSubmit2; a game thread takes it only when a submit is held back (`pend_held`). Presents are made on the presenter thread | a recursive lock (`runtime/gfx_present.c:47`) held over submits and vkQueuePresentKHR: no better there |

One thing is the other way round: TotK Recomp replays on the thread that submits (`REPLAY_ASYNC` 0, `cfg.c:909`), so its game waits
for the whole recording, which the render thread here takes away.

The first row is the one that touches every frame, and the first to measure. TotK Recomp's own numbers for it: a Radeon 680M went
from 45.2 to 57.5 fps when its frame wait could run a frame ahead (6fbdb78a). Longshot's architecture page has the other side: an
earlier answer to the frame wait made shadows flicker in Ocarina of Time.

What `RX_VK_TOTK_FRAME_AHEAD` holds to: the asked frame is recorded first; the wait is as before without the render thread or the
VRAM mirrors, when the value is not the newest presented frame's, and while a part that read guest memory in place is still on the
GPU. What it does not have of TotK Recomp's guards: the depth query patch `qstamp` (query results a frame old can be thrown away by
the game: its shrine lamps' reflections flickered), the second copy of the grass cut map, and the wait for a small target drawn
once.

**Run since** (2026-12-29, [branch-issues-0629.md](branch-issues-0629.md), "Tried, and not kept"): it refuses nearly every frame at the opening jump's ledge, gives
nothing once it waits for the whole recording, and can go ahead of a frame whose submission is stopped and not recorded. Leave it off.

## What a run should look for

- **1**: `vk: whole-target clears recorded as their pass's load op: N` in the log. The picture unchanged: sky, shadows, menus, map,
  the water's reflections. GPU time with `HOS_AB=RX_VK_LOAD_OP_CLEAR=0`.
- **2**: nothing. A new `FATAL` naming vkBeginCommandBuffer or vkEndCommandBuffer means a recording was broken before too.
- **3**: `HOS_AB=RX_VK_TOTK_FRAME_AHEAD=1` at Lookout Landing and in a fight: fps, 1% low, frames over 25 ms. The log says
  `vk: TotK a frame ahead of the GPU (RX_VK_TOTK_FRAME_AHEAD): on` and every 3,000 frames how many went ahead and why the others
  did not; mostly "guest memory read in place" or "not the frame presented last" means it did nothing. Then look, with it on: shadows
  and lamps' reflections flickering, grass cut or burnt coming back, item icons and photographs, characters' stretched models,
  the exposure when leaving a cave.
- The waits as they are: `vk: invalidate ... the catch-ups waited X ms each`, `nvn: GPU waits in 5 s`, `vk: frame overlap`.

## What was checked, and what was not

- Game-free tests, run by name: new `test_totk_frame_ahead`, `test_record_check` and cases in `test_target_layouts`. Copies of the
  code of (1) and (3) broken in four and five places each failed them. About 60 neighbours pass (the pass, recorder, FSR, mesh
  fallback, switch table, HOS_AB, render thread and NVN host tests). `test_vk_ubo_ssbo_fast` and `test_mesh_fallback_capacity`
  each failed once on the busy PC and passed when run again; the cause was not looked for. `test_mesh_fallback_layout` was
  skipped (no spirv-val here).
- `vk_draw.cpp`, `vk_replay.cpp` and `nvn_native.c` were compiled alone with the build's flags, or close to them. Not built: the game.
- Not checked: any picture, any speed, whether (3) ever goes ahead in the game, and the return address of its site beyond the
  code around it and progress.md's note of the call at `0x806ce088`.

## Every commit of the range

| Commit | What | Here |
|---|---|---|
| 31686b7e | explicit writes for push sets under validation | left out: a fault of one layer version. `RX_VK_CMD_FAST=0` turns the templates off for a validation run |
| 811b8e16, 4c17bce5 | a steady depth for ReShade, off by default | left out: this fork has ReShade depth of its own |
| 88ed41ce, 2c07c09c, 1c2728fe | the startup monitor | not for this fork: outside the renderer |
| e364ef30 | oversized startup windows | not for this fork: outside the renderer |
| 8c11c7c2, a1314f4e | the character mask for FSR 3.1, off by default | left out: a matter of looks that needs runs. The reactive mask here is of the transparents (`RX_VK_REACTIVE`); TotK Recomp's mask is the G-buffer target 0's green |
| 1ec647ff | the shader probe's stored inputs | not for this fork: its own tool |
| a9aeabf9 | the presentation rectangle as one snapshot | already here: the window's geometry is read under one lock (`host/display_pointer.h`), the rectangle made for each present |
| d19c22a3 | bad mip levels and negative offsets | already here: `vk_xfer.cpp` `resolve` |
| 90af360e | its scheduler's diagnostics | not for this fork |
| 00220a41 | game version 1.1.1 | not for this fork |
| 34ad0c3b | uploads stop when recording or staging fails | taken in part (2). Not its check of the staging memory's flush |
| 4ceabc25, 8b831ddb | only the fast link of a pipeline, off by default | left out: a start 1.2 s slower on an NVIDIA card, and Longshot's stage libraries (`RX_VK_GPL`) link a first draw here already |
| 6fbdb78a | VRAM mirrors on AMD's integrated GPUs under Windows | left out: no such GPU here to measure on. Its text is the evidence for (3) |
| da8be000, df44eb64 | grass fade-in | left out: see below |
| be393d21 | motion paired by the draw's identity, off by default | already here another way: `totk_motion.h` pairs by program, indices, vertices and the nearest place |
| a03c408a | cave meshes on Qualcomm's driver | not for this fork |
| e93832c1, 07058f9e, 1e63b98f | feedback draws and floors | fix/floor21's |
| 83c3864f, cf4f4f1f | loop_checkpoint | not the renderer: fix/tr-host's page |
| 8adbbbfe | texture, mirror and save recovery | its mirror over an unfinished write, slot token, `samp_gen` order and 64 MB blocks: already here (`mirror_make`, the replay's order, `vk_bank.cpp`, `vk_vma.cpp`). Its late finalize of an older texture: left out, a release here only marks the image at the address, and no fault of the kind is known. vkBasalt: Linux only |
| 07632993 | the scaling draw without 64-bit floats | not needed: programs are known by the hash of the game's own code (`Program::key`), not of the SPIR-V made for the GPU |
| 38dc4962 | Reflex markers while Off, XeSS's pipeline cache | already here: `RX_VK_REFLEX_OFF_PACED`, `longshot_xess_pipelines.bin` |
| 1ecbe0e5 | whole-target clears | taken (1) |
| 90e7f3a8 | the scene before the game's own FXAA | not needed: the engine runs on the light target before the bloom, so before any FXAA. `RX_VK_TOTK_UPSCALE=1` reads the copy before it |
| 31bd9850 | its configurator and menu | not for this fork |
| 134cd367 | XeSS views, DLL errors, `mvid_pick` | not needed: the library is loaded once by its full path and kept, the extension lists have no fixed room, the device is not destroyed. `mvid_pick` is be393d21's |
| 958defb9 | null model variant | not the renderer: taken on fix/tr-host |
| 07d8272 (named) | the exit under the validation layer | left out: no such hang is known here. If a validation run hangs at its end: `host/hos_close.c`, TerminateProcess once the close work is done |
| daf3ebb (named) | its performance tool | not for this fork |

**Grass fade-in (da8be000), what it would take.** Eight places in 1.4.3 where a grass family's draw function loads its distance
factor, and the seven draw calls' return addresses with the registers and stack places that hold each cell, found again in the
Switch 2 build; a value for each draw carried through the command stream to the renderer; and a vertex and fragment variant of the
grass programs that drops pixels by a dither, made at the SPIR-V level as `totk_motion_spirv.h` does for motion. First look
whether near grass pops in on the Switch 2 Edition too: nobody has.
