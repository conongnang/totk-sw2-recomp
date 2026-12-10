# Branch fix/setupprep: the shaders and pipelines prepared at the setup, not at the first start

The user's ask: whatever shader translation or pipeline preparation still happened at the game's first start (a
start-up screen, a precompile pass, a driver-cache rebuild) happens in the setup instead, so the first start goes
straight to the title and as few pipelines as possible compile in play. All runs on this PC's RX 9070 XT (AMD driver
26.11.2), `-Exclusive` for the walks.

## How the player's path was simulated

`work\branch-tools\setupprep\` (not committed): `player_build.ps1` copies the builder as `TotK-NS2E-Setup.exe` into a
fresh folder (`work\player<X>\`), points `APPDATA` and `LOCALAPPDATA` into it (fresh per-user folders: an empty builder
cache, shader store and played store) and runs `build --profile <player>\profile --game <nup>`, as the setup's picker
does (a build slot taken). `player_run.ps1` (main's `totk_run.ps1` with the program swapped) starts the setup program
with no arguments in the GPU queue, as a player's second click does: the fast check, then the game with the profile
beside it. `walk.ps1`: the pristine test save, Continue (Lookout Landing), a walk with camera turns, 200 s,
`RX_VK_FRAME_TRACE=1`. `summary.py` reads the log and the frame trace. Each player folder's game exe has its own path,
so AMD's driver archive is new (cold) for each, as on a fresh install. The sandbox is off, as for a player (it is off
by default: `docs/dev/reference/sandbox.md`; the log says `sandbox: off (HOS_SANDBOX=unset)`).

## What the first start still did (main, ea4f0e41)

Player A (main's builder, a list in the tree as a release carries one: 8,303 pipelines made by
`totk_pipeline_list.py make` from this PC's stores, a superset of the uploaded 5,822):

- **The setup**: 16 min (8 min compile from nothing, then the preparation: 23,979 programs in 56 s, 88,000 stage
  libraries in 333 s, 4,973 noted pipelines and 132 compute pipelines in 27 s). It said `shaders: the driver's shader
  cache is the confined game's, ...\Packages\totkns2e.game\AC\AMD\VkCache`, and `the preparation's own process: the
  first start of the game builds them again`.
- **The first start**: the start-up screen for 3.0 s, of which the warm `4973 noted pipelines ... and 132 compute
  pipelines built into the pipeline cache ... in 1.0 s` (our pipeline cache answered them all on AMD: `the pipeline
  cache not written: nothing new`), then the title.

Two faults:

1. **The preparation filled a driver cache the default game never reads.** fix/prepare2 and fix/precache pointed the
   preparation's AMD and NVIDIA driver caches at the AppContainer's folder whenever `HOS_SANDBOX` was not `0`, taking
   the sandbox as on by default; it is off by default, so the unconfined game used `%LOCALAPPDATA%\AMD\VkCache` and
   the setup's driver work (1.4 GB archives in the container folder, seen there for every build on this PC) was wasted.
   On AMD our own pipeline cache still answered; on NVIDIA, whose pipeline cache answers from its driver's disk cache
   (#2869's runs), that is exactly the case where the first start compiled everything again.
2. **The preparation never leaves the marker** (`longshot_pipelines.bin.built`), so every first start ran the warm
   behind the start-up screen: 1 s here with a warm cache, 15-166 s with a cold driver cache (fix/precache's P1 build,
   #2869's NVIDIA run).

## What changed

1. **The preparation uses the confined game's driver caches only when the game is confined**
   (`build-driver/src/shaders.rs` `game_confined`, `confined_driver_cache`, `confined_nvidia_cache`): `HOS_SANDBOX`
   on, true, yes or strict, as `sandbox_windows::wanted` reads it. Unset, the preparation and the game share the
   user's own driver folders. Test: `shaders::tests::the_preparation_compiles_into_the_confined_game_s_driver_cache`
   (and `..._nvidia_cache`), now with the default unconfined.
2. **The preparation leaves the marker when its drivers' caches are the game's** (`shaders.rs` `marker_for_the_game`,
   `MARKER_VAR` = `LONGSHOT_PREPARE_MARKER=1` set by the builder on Windows: the game unconfined, or confined with both
   drivers pointed at the container or named by the player; `gpu/vk/warm_bounded.h` `withholds_marker`,
   `vk_draw.cpp` `prepare_withholds_marker`). The first start then loads at create calls; its existing check
   `notes_lost_by_driver` samples 48 notes against our pipeline cache and the driver and builds them again before the
   title when they are missing (an NVIDIA cache that does not answer, an evicted cache), so the worst case is today's.
   A preparation that just left the marker does not go on to load at create itself. `LONGSHOT_PREPARE_MARKER=0` (the
   player's environment) keeps the old way. Linux unchanged (the game's drivers get folders of their own at its start,
   `build_core::driver_caches`, which the preparation does not). Tests: `tests/test_warm_bounded.py`
   (`withholds_marker`; fails to compile on main), `shaders::tests::the_preparation_leaves_the_marker_only_in_the_game_s_driver_caches`.
3. **A fresh pipeline list** from a tour on this branch (below), checked; nothing uploaded.

The setup already shows the preparation's progress (`@@progress`, the builder's "Preparing shaders" bar), the warm
included: nothing to add there.

## Measurements

| Run | Builder | List | Setup said | First start: start-up screen | Warm at the first start | Compiled in play | Translated in a draw | >50 / >100 ms, worst | Draws left out |
|---|---|---|---|---|---|---|---|---|---|
| spA1 | main | 8,303 (local) | container cache, "builds them again" | 3.0 s | 4,973 + 132 in 1.0 s | 45 | 8 (67 ms) | 13 / 4, 435 ms | 144 |
| spB1 | this branch | the same | "the first start loads at create calls" | **1.2 s** | **none** (`driver's shader cache has 48 of 48`) | 45 | 8 (69 ms) | 9 / 2, 223 ms | 99 |
| spN1 | this branch | **none** | | 1.2 s | none (nothing noted) | **1,702** | 10 (42 ms) | 18 / 9, 529 ms | 154 |
| spC1 | this branch | **8,634 (fresh tour + local)** | "the first start loads at create calls" | 1.3 s | none (48 of 48) | **37** | 8 (78 ms) | 12 / 5, 322 ms | 140 |

("Compiled in play": the play files' `compiled` counts, pipelines the driver compiled in the session; the walk ran
while another player build used the CPU, so frame times are rough, counts are not.)

## The pipeline list

The tour: `scripts\totk_pipeline_tour.ps1 -Name tour-sp` on this branch's `work\game` (built without any list, so it
records only what play made, every key after prepare2's key fix): opening 483 pipelines, shrine 1,946, kakariko 987,
field 2,404, tower 2,380, night 2,655, depths 2,624; kept as `work\pipeline-tour\longshot_pipeline_states.bin`, 3,638
distinct pipelines.

The list: `python -I scripts/totk_pipeline_list.py make --out work\release-list work\pipeline-tour\longshot_pipeline_states.bin work\release-list-old\totk-pipeline-states.bin.xz`
(the tour first, its title first, then this PC's stores as merged by a plain `make`): 8,634 pipelines (8,510 graphics,
124 compute), 3,341 program variants, 96,732 bytes xz, SHA-256 `ab9433416bb0284d46ec6becf16a03c3a51ffdbd2bd54c8b0dc83fcf68cd1b68`;
`check`: a list a release may carry. The uploaded one (2026-12-07, carried by 0.2.0 and 0.3.0) has 5,822.

**Release 0.4.0's notes format 2** (fix/release040 raised `kNotesFormat`): the list is a state list (`HKSTATE2`,
552-byte `StateRec2`), not notes; fix/release040 does not change `StateRec2` or `scripts/pipeline_states.py`, and every
build makes its own notes (format 2 there) from the shipped state list at the preparation. So this list serves the
0.4.0 build as it is.

## What the release must do

Upload (the maintainer, signed in): `gh release upload pipeline-states --repo conongnang/totk-sw2-recomp --clobber
work/release-list/totk-pipeline-states.bin.xz work/release-list/totk-pipeline-states.md` from this worktree
(`D:\git\totk-sw2-wt\setupprep`). The release workflow's `release_github.py build` fetches it and adds it to the tree.

## What is left

- **NVIDIA**: whether its pipeline cache answers the game's process after the preparation now that they share one
  driver folder; a player's log line `the driver's shader cache has N of 48 noted pipelines asked` at the first start
  says (under 1/2: it builds them again before the title, as before).
- **Programs translated in a draw** (8-10 a walk, 40-80 ms in all, the same with the fresh list): their stages are in
  no shader list the build makes (branch-prepare2 section 3: control sections the game makes elsewhere, and stages in
  neither the RomFS nor the image), so no list can name them into the setup (`state list: ... 1090 with stages not in
  the seed`); the first session translates them once and the shader store keeps them. Closing it means finding those
  stages' bytes in the player's own dump.
- The list still carries the stale records (1,090 programs whose stages no build finds: pre-key-fix records of this
  PC's older stores). Harmless (not noted, about 30 KB); a `make` that drops them would need the shader list.
- The title's first frame (200-500 ms) is texture uploads, not shaders (branch-prepare2 section 4).
- With the sandbox on, the confined path is unchanged except for the marker; not run here.

## Commits

See `git log main..fix/setupprep`.
