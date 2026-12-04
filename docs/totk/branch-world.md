# fix/world: the open world

The open world seen for the first time: the surface (Kakariko Village, Hyrule Field), the Depths, the map screen,
the inventory, the save list. It renders right in every place looked at; the fixes on this branch are the smaller
texture and replay items of `progress.md`. Runs `world-1` to `world-4`, all from `profile-totk` with the pristine test
save put back first (`-Pristine`), `HOS_INPUT_FRAME_CLOCK=1`.

## Commits

- `d478c57f` The mods' BNTX decoder (`gpu/vk/texture_decode.cpp` `mkwvk_texture_decode`) reads the Switch 1 GOB when
  bit 8 of its block-height argument is set (`MKWVK_TEXTURE_DECODE_NX`, `gpu/vk/vk_api.h`: the API keeps its shape, no
  Rust change), and `host/rx_backend.c` `hos_texture_decode` sets it for TotK's build. Test: `test_texture_decode`
  (a Switch 1 case: read right with the bit, wrong without it; the bit does not hide a bad block height).
- `6ffe78b7` `copy_t2t` (`gpu/vk/vk_xfer.cpp`): a multisample source copied into a single-sampled target of another
  size (`nvnCommandBufferDownsample`'s case) is resolved into a single-sampled image of the source's size, then
  blitted (linear when the game asked and the format filters). The resolve images are kept per recording thread, by
  format and size, at most four, never destroyed (no command buffer in flight loses one). The first one is logged
  (`vk: a multisample downsample: ...`). `test_target_layouts` got a stand-in for it.
- `a8b86d20` `nvnCommandBufferReportValue` inside a render pass no longer ends the pass. It is recorded as a 4-byte
  ClearBuffer with `report = 1` (`nvn_p_clear_buf`'s old `pad`, `gpu/render/rx_nvn.h`); the replay
  (`gpu/vk/vk_replay.cpp` `NOP_CLEAR_BUF`) writes the value on the CPU in stream order as before, and with a pass open
  keeps its GPU fill (`pending_reports`) until the pass has ended: at the top of the next op with no pass open, before a
  later clear (which may clear the same word), and at `finish_recording`. Logged once: `vk: a reported value inside a
  render pass ...`. `test_replay_write_order`: three cases (in a pass: the pass stays open and the fill comes after it;
  a clear after it keeps its value; outside a pass as before).

## How to reach the open world (scripted input)

The save list's cursor does move with the d-pad: in runs g2 and g3 of fix/textures the list was not open when DOWN was
pressed. With the frame clock, `22:A` (Continue) and `26:A` land on "Load save data?" for the newest slot; `29:B` goes
back to the list ("Select save data to load"), and DOWN (`/300` holds, a second apart) moves the cursor:

| Slot (list order) | Place | Script after `22:A,26:A,29:B` |
|---|---|---|
| 1 (newest, `slot_05`) | Yamiyo Shrine | `32:A,35:A` |
| 2 | Kakariko Village (surface) | `32:DOWN/300,35:A,38:A` |
| 3 | Hyrule Field (surface, by a road) | `32:DOWN/300,33:DOWN/300,35:A,38:A` |
| 4 | Lookout Landing Skyview Tower | three DOWNs |
| 5 | Hyrule Field (surface, night-ish, forest edge) | four DOWNs |
| 6 | Central Hyrule Depths | five DOWNs (run world-2: `32:DOWN/300,...,36:DOWN/300,38:A,41:A`) |

No slot is on a sky island. The world is drawn about 25 s (1,500 presents) after the last A. `HOS_INPUT_LIVE` works
too (runs world-1 to world-3), with a latency of up to about 10 s of game time between the line written and the press in
a busy scene; the live `!shots <ms>` command did not change the screenshot interval (left alone).

## Runs and what they showed

| Run | What | Showed |
|---|---|---|
| `world-1`, 180 s, shots every 30 | live input: B, DOWN, A, A (Kakariko), camera, MINUS | the save list with all six thumbnails right (WriteTexels in the Switch 1 GOB: right); the loading screen's map right; Kakariko Village right: terrain, paths, grass, trees, houses, NPCs, Link, HUD, minimap; the sky at dusk with clouds; the map screen (surface) with its rendered terrain, contours and labels right. 60 fps, 4,400-5,600 draws, 57-72 draws a frame skipped ("a draw without a program") |
| `world-2`, 180 s, shots every 60, `RX_VK_PASS_TIMING=1`, present trace | the Depths slot, PLUS (inventory), MINUS (Depths map) | the Depths right: lightroot-lit ground, trees, gloom-glow plants, Link with the lit shield; the inventory's fused weapons' icons right (Captain III Reaper and the others: WriteTexels right); the Depths map: pale revealed area with pink gloom patches. **930 draws a frame skipped** in the Depths for want of a program, of 2,390 |
| `world-3`, 170 s, shots every 600, present trace | Hyrule Field slot, walking and swinging in grass | Hyrule Field right: road, grass blowing, trees, rocks, distant hills, clouds; 60 fps, 3,400-3,500 draws, 80-90 skipped |
| `world-4`, 130 s, shots every 30 | Hyrule Field slot, `72:LRIGHT/1200` then five Y swings in the same tall grass, then back | the grass Link swung through is gone (frame 4500 before: thick blades in front of him; frame 4890 after: bare ground there), so the cut appears to reach the GPU-written grass map; 60 fps |

No run logged `unimplemented`, a fatal, a downsample or a reported value: **TotK called neither
`nvnCommandBufferDownsample` nor `nvnCommandBufferReportValue`** in the open world (surface, Depths, map, inventory),
as in all the runs before.

## Missing objects: draws without a program (fix/shaders)

Already fixed on main (fix/shaders merged: all 707 failing programs now translate); this branch predates that merge.
What this branch saw, for the record:

`gpu/vk/vk_draw.cpp` line 10813 (`SKIP_HERE` after "a draw without a program"): Kakariko 57-72 a frame, Hyrule Field
80-90, the Depths about 930 of 2,390 (39 %). The logged stage codes (the first 12 a run): `1:b85cc03c387761ae` (every
run), `1:ee285a555b9e49bb` (Hyrule Field). They are among the 707 programs that fail to translate (next-steps.md,
part 2). The Depths, where whole kinds of objects are missing, is the place to check that work.

## Performance (RX 9070 XT, Ryzen 9 9950X3D; 2560x1440 internal, 3840x2160 window texture)

| Scene | fps (mean) | 1% low | p99 | Game frame work (CPU) | GPU time |
|---|---|---|---|---|---|
| Hyrule Field, standing (world-3, frames 4000-4700) | 60.0 | 57.9 | 17.2 ms | 4.6-5.7 ms | 3.0 ms |
| Hyrule Field, walking and swinging (world-3) | 59.7 | 35.7 | 17.2 ms | 5.4-8.5 ms | 3.0 ms |
| The Depths, standing (world-2, pass timing on) | 60.0 | 34.6 (a screenshot each second) | 25.9 ms | 4.0-5.4 ms | 3.2 ms |
| Kakariko Village (world-1) | 60.0 (44-57 while the camera turned: pipelines compiled) | - | - | about 6 ms | - |

From the present trace (`HOS_PRESENT_TRACE`, screenshot frames left out), the vi log's "the game's controller: frame
work" lines and the renderer's "GPU time" / "render thread" lines. The game holds interval 1, so 60 fps is the ceiling
(next-steps.md 1.2); below it the run is **neither CPU- nor GPU-bound**: the game's frame work is 4-9 ms, the render
thread's jobs about 4.5 ms a frame, the GPU about 3 ms. Above 60 the game's own CPU work would bound it first (about
7 ms: 140 fps). The 1% lows come from hitches: a screenshot costs about 10 ms (world-2's hitch every 60 presents was
`RX_VK_SHOT_EVERY=60`), and the first swing of a weapon cost two frames of 187 and 130 ms (world-3, frames 5545 and
5637), new pipelines on a cold cache (the builds here do not prepare shaders: next-steps.md part 2, stutter). By GPU
pass (world-2): the scene passes 66 %, the stream's uniform updates 17 % (0.52 ms, 5.7 spans of 93 us a frame),
barriers 9 %. Nothing clearly cheap and safe to change was found.

Other side notes: Ocarina of Time is no longer supported by this fork (the user's decision, 2026-12-04), so the
decoder's TotK gate and the replay changes were not checked on OoT.

## Ruled out

- The d-pad in the save list: it works (above).
- Terrain (the CPU-filled ASTC arrays), grass, trees, the sky and clouds, distant LOD, the surface map's terrain, the
  loading screen's map, save thumbnails and fused weapons' icons: right in the pictures above.

## Left, and where to look

- **Grass cut by a weapon** (the GPU-written grass maps the CPU reads back; TotK Recomp `docs/agents/symptoms.md`:
  "cut grass stays up"): world-4 shows the grass gone where Link swung, from screenshots at 1280x720 a few hundred
  presents apart. Likely right; a closer look (the same spot from the same camera, before and after, or a frame dump of
  the grass map) would settle it. Pick targets (Ultrahand, Recall) were not tried.
- **Water** was not looked at closely (no slot stands by water; Lantern Lake is near Kakariko). **Shadows** look
  right at dusk but were not checked at noon. **A sky island**: no slot is on one; the Lookout Landing slot's tower
  launches there.
- **The Depths map**: a pale revealed region with pink gloom and dark specks; it matches how the console shows a
  revealed Depths map as far as remembered, but wants a console picture to be sure (a black "C" shape left of the
  centre is unexplained).
- `mkwvk_texture_decode`'s Rust callers (`game/crates/content/src/assets/bntx.rs` `gob_offset`/`swizzle`, the pack
  writer) also write BNTX levels in the Switch 2 GOB: a TotK texture pack made by it would need the same choice.
