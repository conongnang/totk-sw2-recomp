# Branch fix/path35: Hero's Path mode drew no path (issue 35)

**Cause.** The game draws the path as an NVN quad strip (primitive 8; its job is `FootprintMgr::AddQuadJob`). The renderer
had no topology for a quad strip and left the draw out, on every card. The reporter's log says so as the mode opens:
`vk: draws of NVN primitive 8 are left out`. The recorded path itself (`footprint.sav`) was there and read.

**Fix.** A quad strip is drawn as the triangle strip of the same vertices (`gpu/vk/draw_key.h`, `topology`): each quad
2i, 2i+1, 2i+3, 2i+2 is two triangles of the strip, wound the same way. An odd last vertex makes no quad, so
`draw_count` drops it (not with primitive restart, where the count holds several strips). The Switch 1 port does the same
(`runtime/vk_pipeline.c`). `tests/test_pipeline_key_values.py` checks the area, the winding and the counts. Pipeline keys
are unchanged. Line loops are the one NVN primitive still left out; the log would name them.

Not the console's to the letter: a flat (not interpolated) vertex output takes another vertex in a strip's first triangle
than in a quad strip's quad.

**Runs** (RX 9070 XT, a copy of a save with 80 KB of recorded path; pictures stay in `work\`). Neither save here had the
mode unlocked: its flag is `0xd29e6024` in `progress.sav` (found from `SeqQueryIsEnableUseFootprintMode`, f_82059af8, and
the game's `GameDataList`), set to 1 in the worktree's copy only.

| Run | What it showed |
|---|---|
| base-3 (before, 2560x1440) | the fault as reported: figure, timeline, no line, and the log's line |
| fix-1 (after, same script) | the line when paused, going back, playing and going forward to the end of the timeline; no draw said left out |
| base-5, fix-2 (before and after, 1920x1080) | the world with the minimap, the Surface, Sky and Depths maps and the world after the map look the same; path mode has its line on all three layers, dim where the path was on another layer |

**Not checked:** an NVIDIA card (the draw was left out before any driver saw it), stamps placed by hand, the death mark (this
save's view had none), frame time.
