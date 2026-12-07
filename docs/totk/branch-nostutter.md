# Branch fix/nostutter: no pipeline compiled in the draw, also where no list reaches

The goal: no stutter for a player, also in places no recorded pipeline list covers. Continues
[branch-precache.md](branch-precache.md) (its stretch, method and F1 numbers) and [branch-prepare.md](branch-prepare.md)
("Graphics pipeline libraries"). All runs on this PC's RX 9070 XT (AMD driver 26.11.2), 16 cores, `-Exclusive`. The
final pair (b4, a4) is on `main` at e6d591f1 (with fix/ultrahand's new translator) plus this branch.

## What was stalling

A fresh install's in-play stutter was not the draws left out but the draws that may not be left out. F1's 23 "in-draw"
frames (10.7 s of excess) were **450 quick builds** (`RX_VK_QUICK_MS=required`: a whole pipeline compiled without the
optimiser in the draw, 6-55 ms each, 10.1 s in all), for draws into targets made in that frame; the 12 "pipeline wait"
frames were the same draws waiting for the program's full build when AMD's per-program gate was busy (2.1 s). Draws on
earlier frames' targets were already left out (15,000-17,000 in a run), never waited for.

## What changed

1. **Graphics pipeline libraries on by default for TotK** (`gpu/vk/no_stutter.h` `totk_default`, `vk_draw.cpp`
   `gpl_wanted`). On for TotK's build id and while the build is not known (the setup's `--prepare-shaders` runs without
   the game module), where the device has `VK_EXT_graphics_pipeline_library` with fast linking, the four EDS3 states and
   `pipelineCreationCacheControl` (the ask without compiling: without it a cold library would be compiled in the draw, so
   the default needs it). `RX_VK_GPL=0` turns it off; `=1` on for any game. With it the setup's preparation warms every
   kept program's pre-rasterisation and fragment libraries (`warm_libraries`, existing code) into our pipeline cache and,
   through `AMD_VK_PIPELINE_CACHE_PATH`/`__GL_SHADER_DISK_CACHE_PATH` (fix/prepare2, fix/precache), the confined game's
   driver cache. In play a pipeline no list names is linked from them at its first draw (vertex input and fragment output
   libraries made on the spot: they hold no shader), the draw goes ahead, and the worker's optimised build replaces it.
2. **The link never waits at the driver gate** (`build_graphics` `link_step`). On AMD the renderer lets one build of a
   program into the driver at a time; the link's steps (the shaderless libraries, and the two shader libraries asked
   without compiling) waited there behind the program's full build: run r1 had single frames of 100-263 ms with nothing
   but `pipelines_ms`, all in the gliding stretch. They compile nothing, so they take the quarantine alone (a program the
   driver faulted on stays out). r2 and later: no link over 20 ms (each is logged: `a library link of ... held its draw`).
3. **What no link serves is built first** (`graphics_pipeline`, `jobs_push` urgent when the entry has no pipeline). With
   libraries on, most new entries draw linked and their optimised build only replaces the link; one whose library is
   cold (a program translated in play: about 17 a run) had its draws left out behind 438 queued optimised builds where the
   world appears (r2: 5,417 draws left out). Ahead of them: r3 129.
4. **A target the game reads back gets its pipeline** (`no_stutter::decide`, `targets_read_back`; `Texture::read_back`,
   set where `copy_b2t` copies a texture into a buffer, or a drawn texture written back into guest memory). Such a draw
   on an earlier frame's picture was left out while its pipeline built, so the CPU read a stale picture: the object pick
   target `ActorDetector(color0)` Ultrahand and the camera read. It now takes the path of the draws that may not be left
   out: linked, else the quick build (bounded: one unoptimised build, 6-55 ms here), else waited. One such draw in a run
   here. `RX_VK_PIPE_READ_BACK=0`: left out as before.
5. **A log line counts what still holds a draw**: every 120 frames, `vk: draws held for their pipeline (not ready, not to
   be left out) ...: N (into targets made this frame, writing memory, turf, read back), X ms in all`.

**Kept as it was, and why** (the review of every remaining synchronous path):

- **Draws into a target made in this frame wait** (linked first now, so rarely). Left out, a target drawn once stays
  wrong: TotK bakes its terrain's normal tiles into new textures drawn in one frame and then copies them on the CPU
  (`drawn_writeback.h`: the ground came out garbled until a restart without it), and a menu's background capture is drawn
  once. With the libraries 4-5 such draws a run are held (114-129 ms in all), against 450 (8.4 s) before.
- **Draws that write memory, and the turf pools' draws**, wait: their writes are read later and no frame repeats them.
- **Compute dispatches wait for their program** (`dispatch`): a dispatch left out is work never done again (MKW's terrain
  holes); compute pipelines are all built at the setup (1,569) and at the first start (0.2-0.6 s).
- **A shader still translating** is waited for (17 programs a run are translated in play: their stages are in no
  shader list, branch-prepare2 section 3); `RX_VK_TRANSLATE_WAIT_MS` bounds it if wanted. 13-64 ms a run.
- **The old behaviour** is `RX_VK_GPL=0 RX_VK_PIPE_READ_BACK=0` (run b4).

Upstream Longshot (D:\git\Longshot, f11da3bc8, merged) has nothing newer on stage libraries, quick pipelines or async
builds than what main already holds (#234 quick pipelines, #1765/#1961 the asks through the play caches).

## Setup cost

| | Stage libraries off (b4) | On (g1, g2, a4's setup) |
|---|---|---|
| The setup's preparation | 35 s (new translator: 23,979 programs) | the same, plus the library warm: 219-261 s on 8 threads (87,954 libraries of 43,977 program variants), with the driver cold |
| Game folder's pipeline cache (`longshot_vk_pipelines.bin`) | 15 MB | 476 MB |
| The confined game's AMD driver folder after the setup | 0.83 GB | 1.34 GB |
| Time to 10,200 presents (start, title, Continue, stretch) | 182-184 s | 178 s |

So about **4 more minutes once at the setup (and after each translator change), about 1 GB more disk**, and no slower
start: the 476 MB cache is read at each start without a visible cost (the stretch reached its 10,200th present 4-6 s
sooner, its loads no longer held by builds). Acceptable, in my view: TotK Recomp's own first start compiles for longer,
and the alternative is seconds of hitching in every new place. The warm is restartable (the `.warming` marker) and
skipped when its stamp (translator, driver, settings) is unchanged, so a rebuild without a translator change costs
nothing (build-3: 16 s).

## Measurements

The stretch of branch-precache.md (Continue at Lookout Landing, the tower's launch, two glides, two walks, about 170 s,
`HOS_INPUT_FRAME_CLOCK=1`, `RX_VK_FRAME_TRACE=1`), from the pristine test save in a throwaway profile, the game folder's
lists set aside (no notes, no state list, no shipped list: `LONGSHOT`'s played store of this worktree empty), the
driver's cache a new folder in the AppContainer filled only by that run's setup (`AMD_VK_PIPELINE_CACHE_PATH` for the
build and the run). Tools (not committed): `work\branch-tools\nostutter\measure.ps1` (`-DriverDir`), `hitch.py`
(fix/precache's).

| Run | What | >33 ms | >50 ms | >100 ms | Worst | In the world (presents 2,400 on): >50 / >100 / worst | Draws left out | Quick builds in draws | Pipeline wait |
|---|---|---|---|---|---|---|---|---|---|
| F1 (fix/precache) | fresh, no list | 72 | 54 | 27 | 2,244 ms | 32 / 13 / 393 ms | 16,789 | 450 (10.1 s) | 2,152 ms |
| r0 | the same on this worktree before its changes | 65 | 47 | 21 | 2,398 ms | 29 / 12 / 299 ms | 15,416 | 450 (8.4 s) | 1,939 ms |
| r1 | libraries at the setup (change 1) | 17 | 13 | 8 | 355 ms | 4 / 4 / 289 ms | 4,483 | 4 (129 ms) | 73 ms |
| r2 | + the link off the gate (2) | 13 | 9 | 3 | 298 ms | 0 / 0 / 49 ms | 5,417 | 4 (116 ms) | 77 ms |
| r3 | + unlinked built first (3) | 13 | 10 | 3 | 300 ms | 1 / 0 / 53 ms | 129 | 4 (114 ms) | 82 ms |
| p3 | r3's build with the release list (fix/precache's 5,856) | 11 | 6 | 2 | 191 ms | 0 / 0 / 26 ms | 85 | | 118 ms |
| **b4** | **new translator, before: `RX_VK_GPL=0 RX_VK_PIPE_READ_BACK=0`** | 72 | 49 | 18 | 1,982 ms | 31 / 8 / 260 ms | 15,708 | 450 (8.4 s) | 2,061 ms |
| **a4** | **new translator, after (defaults)** | 14 | 9 | 3 | 298 ms (title) | 0 / 0 / 46 ms | 95 | 4 (117 ms) | 94 ms |

(The pipelines the driver compiled in play stay about the same, 1,630-1,760 in 50-53 s of worker time: what changed is
that none of it is in a draw. In p3 the first start built the list's 3,944 pipelines from the driver folder; 7,073
were made in the run in 2.2 s.)

What is left in a4/r3: the title's first frame (163: 270-300 ms, texture uploads and the textures made, branch-prepare2
section 4) and the world's first frames (2,100-2,230: 60-300 ms, texture uploads, the 17 programs translated in play, the
first links). In the world, from present 2,400 on, no frame over 53 ms.

**Artefacts.** Run s3 (r3's state, a picture every 150 presents, 69 pictures) shows the world complete at the first
picture after it appears (2,250) and through the walks and glides (2,550, 5,100, 8,400 looked at closely): the ground
baked right, no missing object, no garbage; the draws left out (129 in the run, spread over a few frames at 1,000 and
2,000-2,500) are not visible in any picture.

## NVIDIA

Not run (this PC is AMD). NVIDIA's Windows driver has `VK_EXT_graphics_pipeline_library` with fast linking (since
531) and the EDS3 states, so the default turns on there too, and the setup fills `<container>\NVIDIA\GLCache` through
`__GL_SHADER_DISK_CACHE_PATH` (fix/precache, unconfirmed). Our pipeline cache holds the libraries either way
(`gpl_libs_cached`): the asks in play are answered from it, whatever the driver's own disk cache keeps. A player's log
with `warmed N stage libraries` at the setup and the `library links tried` part of `vk: a frame:` would confirm it.

## What is left

- An NVIDIA (and an Intel) player's log, as above. Intel's Windows driver: `IntelDriverGate` still wraps the link.
- The 17 programs translated in play each start (stages in no shader list) have cold libraries: their draws are left
  out for a moment where the world appears (r3: 129 draws). Finding their stages (branch-prepare2's 14 of 506) closes it.
- The title's and the world's first frames are texture uploads (branch-prepare2 section 4), not pipelines.
- The 476 MB pipeline cache is held in memory for the session by the driver; not measured as a problem on 32 GB.
- Compile shaders "All" (predicted pipelines) is now redundant for stutter: libraries cover every program.

## Decisions for the user

1. Libraries on by default for TotK: about 4 minutes more at the setup after each translator change and about 1 GB
   more disk, for no in-play compile stalls. `RX_VK_GPL=0` turns it off.
2. Draws into targets made in the frame still wait (linked, so rarely), because leaving them out would leave TotK's
   baked terrain tiles wrong for good. A stricter "never wait" (`RX_VK_PIPE_SKIP=2`-like for pipelines) is possible but
   was not made.
3. Read-back targets (the pick) now get their pipeline, with a bounded quick build at worst.

## Commits

See `git log main..fix/nostutter`. Tests: `tests/test_no_stutter.py` (and `tests/test_draw_side_effects.py` takes the
new decision).
