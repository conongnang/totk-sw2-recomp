# fix/ls-drawahead: a helper thread prepares the next draws for the render thread (2026-12-27)

Longshot `d44ed8e69` (#4220, 34 files) ported. **On from 6 physical cores** since it was checked and timed in the game (at the end of this page); `RX_VK_DRAW_AHEAD=0` turns it
off, `=2` checks it. What the check's first run called wrong was the check's own mistake.

## What it does

The render thread sets the frame rate on this project's PC. A second thread walks the same command stream up to 510 draws ahead,
with the state alone, and writes a packet for each plain draw: its program, pipeline, descriptors (what changed since the draw
before), vertex and index buffers. `draw()` takes a packet only while everything it was read against still holds, and makes the draw
itself otherwise, as without the helper. The helper makes no Vulkan call and no pipeline, texture or buffer. What it does not know
yet it names, and the render thread tells it.

With the switch unset no thread starts and nothing is prepared: each draw asks a few plain values more.

## What can be gained

From the last play log of 2026-12 (3,670 to 3,694 draws a frame at 88 to 90 fps, GPU 7.9 ms): the render thread works 11.4 ms a
frame. 4.2 ms of it is making draws, 1.36 ms of that descriptors, 0.53 programs, 0.23 pipelines, 1.26 commands. The helper can
only take a part of those 4.2 ms, and nothing of the presents (5.3 ms) or the commands themselves.

Longshot's own numbers: +5.3 % fps and +10 % for the 1 % low in its densest place, its render thread's draws from 4.45 to 3.07 ms
(Ryzen 9 9900X, RTX 4070 SUPER). Not all are better: at 4K with DLAA the 1 % low lost 4.5 %, and an RTX 3060 laptop had no more fps
and a lower 1 % low (45 to 41, 47 to 45). The process took 12 to 21 % more CPU time.

## Which of TotK's draws have a packet

Longshot leaves mesh draws out. That costs TotK nothing: none of its draws is one (the 5,745 graphics pipelines recorded from it
have none, branch-precache.md; "mesh shaders used" in the log is the device's feature). What is left out here:

- draws whose counts the GPU writes (`NOP_DRAW_INDIRECT`): the helper does not walk them;
- programs that write storage buffers, use storage images, texel buffers or handle tables, take a storage buffer's address from
  another bank than the driver's, have constants a mod scales, or compare a colour texture as depth (this fork's depth twins).

**The share is not known.** The log names no program kinds a frame, so no number was made up: the helper's own line in a run has
it ("prepared", "a program left alone").

## What a draw depends on here, and where it is asked

| Input | How |
|---|---|
| Textures and samplers registered, textures gone, the submission's part, buffers given back or remade, mods' hooks, bindings | in every packet, compared at the draw (`usable`), as Longshot |
| A texture pack's images (on, off, a file gone) | packed with the samplers' generation (`samp_pack_gen`); Longshot does not ask it |
| Which variant of a program is drawn | the packet's program is taken only while registrations, bindings and hooks are as they were (`program_stands`); Longshot looks at the packet's kind alone |
| A storage buffer ends with its pool (`RX_VK_SSBO_POOL_END`, the Depths' terrain) | the helper ends it by the same rule (`ahead_pool_end`); a change of the pools refuses the packets |
| The camera's jitter for the upscalers (`totk_taa`) | the scene's camera is bound from the frame's own copy at each draw (`bind_desc`) |
| Depth twins | the program is refused |
| A first use whose upload is put off | the packet is refused, and the draw goes the usual way |
| Attachments missing, quality rows (render scale, shadow size, anisotropy), dynamic resolution | the targets and their formats are read by `draw()` itself, before a packet is looked at; samplers by the samplers' generation |
| An engine's or a preset's passes in the middle of a draw (upscalers, ReShade, filters) | `draw()` binds all of the packet's own again after them |
| Grass and shadow changes | they change the stream or a uniform buffer's bytes: read by the walk, or bound by address |
| Diagnostics that watch each draw's own binds (`RX_VK_WATCH_PROG`, `RX_VK_VERIFY_MIRRORS`, the texture memo's off and check) | the helper is off with them (`ahead_allowed`) |

## The core it runs on

A core of the fastest kind, next below the render thread's, never a hyperthread of it, never a pinned recorder's, wholly inside the
process's affinity (`gpu/vk/ahead_core.h`). On the i7-13700 the render thread has 0xc000 and the helper 0x3000. Longshot shifts the
kept mask down by its width, which is an E-core where a CPU numbers its kinds in turns. Where no such core is left the helper may
run anywhere but on the render thread's core, and where the host keeps no core it is not pinned, as Longshot.

- The game's threads are not kept off the helper's core, as in Longshot. On `main` since `fix/tr-host` the main thread, the
  Presentation Thread and the recorder share the seven other P-cores (0x3fff), the helper's among them: four threads on seven
  cores. If a run with the helper shows a worse 1 % low, `frame_cpus` leaving 0x3000 out is the first thing to try.
- `RX_VK_RT_HOME=1` may let the render thread leave its core for a while when another program holds it, then onto the helper's too.

## Switches

- `RX_VK_DRAW_AHEAD`: unset: on from 6 physical cores; 0 off; 1 on; 2 the check: nothing taken, every packet compared with the draw as made. `HOS_AB` may
  flip it.

## Left out of Longshot's commit

- The device policy's `draw_ahead` and its tests: the same rule is `ahead_core.h` `by_default` here.
- The parts for macOS, headsets, `RX_VK_ADMISSION`'s handover, segment binding, glass inputs: this fork has none of them.
- Its doctest layout: the packet test is `tests/draw_ahead_test.cpp` with `tests/test_draw_ahead.py`, in this fork's way.

## The check's first run: uniform buffers called wrong

The main session's run with `=2` (2026-12-27, no crash) compared about 9.1 million packets: programs, pipelines and vertex buffers 0
wrong, descriptors 305 wrong (87, 144 and 74 in the last three of the log's eight check lines). The 30 the log names are all one program's
uniform buffer of 0x60 bytes: the packet had the game's memory, the draw a buffer that was not the recording's stream.

**Cause: the check, not the packets.** A uniform buffer the stream updated is bound as a copy in the recording's stream (512 KB). A
recording that needs more goes on in a bigger one and keeps the first, for what is bound from it. The draw made its small copy,
then a later copy of the same draw did not fit (119 KB were left) and moved the recording. The check asked only for the stream in use
at the end, and called the first copy wrong. Longshot's check has the same line.

- From the code: with `=2` a draw builds all its descriptors anew, and the only buffer of a recording's own that `uniform_range` can
  give is its stream at that moment.
- From the log: the first eight mismatches each come right after one of the eight lines "a recording needed more than its 512 KB
  stream" (the log stops at eight of those). No check line has a mismatch before the first of them. Each "right" buffer goes with one
  stream, and is never itself the stream in use.
- Not named by the log: which later copy asked for the room, and the 275 mismatches past the first 30.

**A taken packet was right there all along**: `bind_desc` makes the same copies at the draw and binds each in the stream it went into.
So nothing of `=1` changed.

The fix: the check finds a copy in any stream the recording has used, and no other: a buffer of the slot's that this recording did not
reach is wrong, so is a copy with no update under it. It is stricter in two places: a copy must have the packet's size, and a
driver bank's bytes are compared in an earlier stream too (they were let through unseen). The check line counts these copies.

## Checked

- `tests/test_draw_ahead.py`: Longshot's cases and this fork's (a pack's images, a put-off upload, the program, the camera's jitter,
  the check over a recording that changes its stream, on the real stream functions, the storage buffer's end, the core). 16 broken variants
  are each caught, five of them Longshot's own.
- The tests that cut or quote the changed code, by name (about 90): they pass. 19 of them were changed for it, most with a stand-in
  for the helper, as Longshot's were.
- 9 tests ask for `g++`, which this PC lacks, and were run by hand with clang++. `test_gfx_world` was run with main's generated
  shader headers copied into the worktree for the moment.

## Merging with main (`30c0832`)

Tried in a scratch folder: two conflicts, both "keep both". In `vk_draw.cpp` this branch's `#include "ahead_draw.h"` and main's
`draw_depth_first` / `depth_first_state` come to the same place before `draw()`; in `switches.md` two rows. The merged renderer files
compile, and the tests either side changed pass on them (`test_gfx_world` had no shader headers there), but for one that needs a
line: `tests/test_upscaler_saved_textures.py` cuts `uint64_t destroy_gen = 1;` from `vk_texture.cpp`, which is
`std::atomic<uint64_t> destroy_gen{1};` here. With that text in the test's cut it passes. Main's new parts of `draw()` go with a packet: the draws that sample a target they write are found from the textures the
packet names, a pipeline still being linked by a worker is asked for its state after the packet gave it, and a pass whose begin waits
for its clears is begun by `draw()` itself.

## Not checked

The check compares a copy's place and size, not its bytes: a
taken packet makes its own copy with the function the draw uses. The Linux side is compiled by nobody here.

## What to look for in a run

Done (1, 3, 4), 2026-12-27. The check: 10 million packets in Akkala, then 6.4 million in Hyrule Field, by a bokoblin camp, outside and inside a shrine, with
the Insert menu opened: 0 wrong in each. The time: six runs of one route in Hyrule Field with no window (`HOS_HEADLESS=1`), three with
`HOS_AB=RX_VK_DRAW_AHEAD=1,3,40` and three the other way round (`RX_VK_DRAW_AHEAD=1` and `HOS_AB=RX_VK_DRAW_AHEAD=0,3,40`), so that each place of the
route has both sides (three alone do not tell the switch from the place): 9.14 ms a frame off, 8.58 on (-0.55, 95 % -0.65 to -0.46), faster at all 21
places; 112 and 119 fps; 1 % low 50.6 and 53.7; the render thread's draws 4.22 ms, 1.08 less. Since then on by itself from 6 cores.
Not checked: an upscaler, a texture pack, a ReShade preset, the Depths, a cutscene's length, any other PC.

1. **`RX_VK_DRAW_AHEAD=2` first**, some minutes in several places (Lookout Landing, the Depths, a menu, a cutscene), then again with
   an upscaler on (the camera's jitter), a ReShade preset, and a texture pack if there is one:
   `vk: draw ahead check: N packets compared: program wrong 0, pipeline wrong 0, descriptors wrong 0, vertex buffers wrong 0
   (M uniform copies in a stream their recording went on from)`. M is above 0 once the log has "a recording needed more than its 512 KB
   stream", as in the second half of the first run's log: only a run with M above 0 shows the fix. Anything but 0 before the bracket is a fault; the first 30 are named in the log (`vk: draw ahead check: ...`). Leave it off then.
2. `vk: draw ahead: the helper thread runs on 0x3000 (the render thread's core 0xc000)`.
3. The share: `vk: draw ahead, the helper, a frame: ... prepared ..., a program left alone ...`, and
   `vk: draw ahead, a frame: N draws, M with a packet (K ahead), ... taken: pipelines, descriptors, vertex, index; refused: ...`.
   Many "before it came" or K near 0: the helper is not ahead, and gains nothing.
4. Then `1` against `0` for time, with `totk_run.ps1 -Exclusive` or `HOS_AB=RX_VK_DRAW_AHEAD`: the render thread's draw time, the fps
   and the 1 % low. `vk: draw ahead, the helper's time, ms a frame: ...` is what it costs.
5. With `1`: a missing or wrong texture, or a flicker, on models that just came into view.
