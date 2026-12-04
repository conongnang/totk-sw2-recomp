# Branch fix/prepare: shader and pipeline stutter

What this branch found and changed about TotK's shaders and pipelines before and during play (next-steps.md part 2,
"Stutter"). All runs on this PC's RX 9070 XT (AMD driver 26.11.2, LLPC), 16 cores, from the pristine test save
unless said; the branch is `main` at 4e1a70e9 plus the commits below (so its preparation still has fix/shaders' 707
failed programs).

## What changed

1. **The builder's `game` command gives the game the build's shader store** (`builder/crates/longshot-builder/src/main.rs`
   `game_cmd`, `build_driver::shaders::configure_store`, as `play` already did). A build with preparation
   (`totk_build.ps1 -Prepare`) writes its program cache against the shader store in the builder's cache
   (`<LOCALAPPDATA>\Longshot\cache\longshot-builder\shader-store`) and records that in the game folder
   (`cache/longshot_shader_store_ref.txt`). `game` (what `totk_run.ps1` and `totk_play.ps1` use) set no
   `LONGSHOT_SHADER_STORE`, so the sandbox granted, and the renderer looked in, the old per-user store
   (`<LOCALAPPDATA>\Longshot\shaders`); the game said "the recorded shader store ... is out of reach; using a separate
   cache", started an empty `longshot_programs.fallback.bin`, and translated in play what the build had prepared (run
   p1: 395 programs translated in play, 2,443 draws left out). With the fix the first start uses the build's 43,441
   program keys (run p2: "43441 program keys kept"; start-up 0.5 s).
2. **TotK prepares from the pipelines this PC's play recorded** (`build-driver/src/build.rs` `PlayedLists`,
   `build-assets/src/pipelines.rs` `gather`). The tools' shipped pipeline lists are Ocarina of Time's, so a TotK build
   shipped none. Now, for any build the tools have no lists for, each build gathers the game folder's own state list
   (`cache/longshot_pipeline_states.bin`, which the renderer writes as the game is played: hashes, formats and draw
   state, GPU-portable version 2 records), the shared shader cache folder's for a profile's game folder, and the files
   `LONGSHOT_PIPELINE_STATES` names (separated as `PATH` is; `0` turns this off), into a store of the builder's cache
   by the game's build: `<LOCALAPPDATA>\Longshot\cache\longshot-builder\pipeline_states\6fc84352f8ff2990\played.bin`.
   The store is shipped as the game folder's `longshot_pipeline_states_shipped.bin`, which the preparation (at the
   build, or at the first start) notes and builds into the pipeline cache before the title. So a cleared cache, a new
   game folder or a translator change (which makes every pipeline driver-cold) starts from everything play has seen.
   The list is made from the player's game: it stays in the builder's cache on this PC, never in git. The store
   follows the builder's cache folder: `totk_build.ps1 -Prepare` sets `LOCALAPPDATA` to `work\localappdata`, so it is
   under there; a build without `-Prepare` keeps the builder's default cache (here
   `%LOCALAPPDATA%\LongshotLauncher\work\longshot-builder`), and its store is there. Either way each build gathers the
   game folder's own list again, so what `work\game` was played with is never lost. Test:
   `pipelines::tests::a_game_s_own_lists_gather_in_its_store_and_ship_from_it`.
3. **The seed pipeline list** (`build-driver/src/shaders.rs` `Early::seed_pipeline_list`): the preparation beside the
   compile placed the tools' `longshot_pipelines_seed.bin` (Ocarina of Time's notes) whatever the game; it now does so
   only when the build is the game it was recorded in, as the build's own placing after the install already did
   (progress.md "Smaller open items"). That path runs only for Linux-built games (`Early::new` returns `None` for a
   Windows game), and this checkout has no seed file, so nothing changed in TotK's runs here.

## How it was measured

The stretch: Continue from the pristine test save into Yamiyo Shrine with `HOS_INPUT_FRAME_CLOCK=1` and
`HOS_INPUT_SCRIPT=22:A,26:A,30:A,42:LUP/3000,45:RRIGHT/2500,48:LLEFT/2500,51:RLEFT/3000,54:LDOWN/3000,57:RUP/1500,58:LRIGHT/3000,62:RDOWN/1500,63:LUP/4000`
(walking and turning the camera once the shrine is up at about 2,100 presents), 130-160 s, with
`RX_VK_FRAME_TRACE=1`, which writes one CSV line a present with the frame's causes to
`work\game\diagnostics\logs\longshot_frames.csv`. A helper read it (`work\branch-tools\prepare\hitch.py`, not
committed: frames over 33, 50 and 100 ms, the worst, the sums of `pipe_wait_ms` and `left_out`) with the log's last
`vk: N presents ... P pipelines (ms), Q programs (failed)` line (pipelines made in this run and the time they took;
programs translated in this run).

**The driver's own cache cannot be made cold here.** AMD's driver keeps its cache outside `work\`: the confined game's
in `%LOCALAPPDATA%\Packages\longshot.game\AC\AMD\VkCache` (6.6 GB) and the unconfined preparation's in
`%LOCALAPPDATA%\AMD\VkCache` (8.8 GB), shared by every agent's runs and the user's play, and the renderer's "driver
shader cache" line looks in neither ("0 MB (no folder found)"). Only the first run (c0) met TotK's pipelines with
that cache cold for them; every later run has the driver answer from its cache, so a pipeline "made in play" then
costs well under a millisecond. Draws left out and pipelines made in play are the counts that do not depend on it.

## Measurements

Before and after, the same stretch: on `main` a first start after a build without preparation (c0) waits 44.6 s
before the title, then has 12 frames over 100 ms (worst 2.8 s) and 6,843 draws left out; with `-Prepare` on `main`
(p1) the build's work was out of reach and 395 programs were translated in play. On this branch, prepared with the
list (p3): 0.2 s before the title, 1 frame over 50 ms (the title's, 359 ms), 140 draws left out, nothing translated
that the census knows.

| Run | Game folder | >33 ms | >50 ms | >100 ms | Worst | Draws left out | Pipelines made in play | Programs translated in play | Shaders before the title |
|---|---|---|---|---|---|---|---|---|---|
| c0 | no preparation, empty caches, driver cold | 29 | 19 | 12 | 2,780 ms | 6,843 | 608 (32,957 ms) | about 1,500 | 44.6 s (23,941 programs) |
| c1 | c0's folder, second start | 25 | 3 | 1 | 274 ms | 65 | 739 (64 ms) | 115 | 0.1 s |
| p1 | prepared at the build, before the store fix | 14 | 7 | 2 | 313 ms | 2,443 | 816 (85 ms) | 395 | 0.1 s |
| p2 | prepared, store fixed, no list | 22 | 8 | 3 | 386 ms | 1,304 | 717 (143 ms) | 136 | 0.5 s |
| p3 | prepared, store fixed, list of 740 | 13 | 1 | 1 | 359 ms | 140 | 1,165 (236 ms) | 136 | 0.2 s |

In the shrine itself (presents 2,300 on), every run but c0 has at most one frame over 50 ms; c0 had 2 over 50 ms and
one of 185 ms there. The hitches that matter are at the title (presents 170-250) and when the shrine appears (about
2,100): c0 had frames of 1,047 and 1,818 ms there (pipelines compiled cold with draws waiting), p2 102 and 132 ms, p3
none over 50 ms. The 33-35 ms frames in c1 are frame pacing, not shaders (no wait, translation or compile in them).

- **c0, the first start of a build with no preparation**: the first start prepares every program before the title
  (44.6 s), then 608 pipelines compile in play for 33 s of driver time, with 6,843 draws left out (missing objects for
  a moment) and seconds-long frames when the world appears. This is what a player sees after any update that changes
  the translation or the driver, whenever no list names the pipelines.
- **p1**: the preparation at the build was wasted (finding 1), and worse than none: the first start believed itself
  prepared, so the programs were translated in play.
- **p2 against p3**: the same prepared folder; the list cuts the draws left out from 1,304 to 140 and the frames over
  50 ms from 8 to 1. With a cold driver (c0) the list's pipelines would be built before the title instead of in play.

The preparation at the build: 57.9 s for the 23,941 programs from nothing (43,441 program keys; 1,570 compute
pipelines; 707 failed, fix/shaders' to fix), about 1 s when the shader store already has this translator's programs,
38.6 s after a change to the translator (the store keys by its stamp). It leaves the game folder a 101 MB program
cache (`longshot_programs.bin`, the SPIR-V kept once in the store: a 517 MB `spirv.zpack` plus a 101 MB copy of the
program cache, shared by every game folder), against 3.06 GB in the game folder when the first start prepares
without a store (run c0). The pipeline cache is 15 MB (6.9 MB with the list's 449 pipelines noted, then grown in play).

## Compile shaders "All"

`--compile-shaders all` (the Insert menu's row, `RX_VK_COMPILE_SHADERS=all`) adds the predicted pipelines: one per
program variant no note names, from the vertex layout and targets the notes have for its modules or signature
(`gpu/vk/vk_predict.cpp`). From TotK's 596 notes it predicted 17,626 pipelines for 15,717 program variants, built in
45.5 s on 32 threads with the driver cold for them (11,281 left out as no draw could ask for them by their vertex
input types); the pipeline cache grew from 15 to 21.5 MB.

**It does nothing for play on this PC.** Run o1 played the opening from `profile-nosave` (which the list does not
cover) in that folder. Its first start sampled the driver: "the driver's shader cache kept 0 of 32 predicted
pipelines asked ... so the predicted pipelines are compiled when first drawn on this driver", and in 150 s play met
25 of the 17,613 predicted pipelines, all 25 compiled in play. The preparation runs unconfined
(`build-driver/src/shaders.rs` `run_once`) and AMD's driver keeps its cache per process context: the build's in
`%LOCALAPPDATA%\AMD\VkCache`, the confined game's in `%LOCALAPPDATA%\Packages\longshot.game\AC\AMD\VkCache`. What the
preparation compiled into the driver's cache is not there for the game; only the files it writes (program cache,
pipeline cache, notes) are. The renderer already says the same of NVIDIA's (`precompile_built_write`), and for that
reason the first play start builds the noted pipelines again itself, in the confined process: the list's pipelines
reach play that way (p3), the predicted ones never do. The opening itself, with nothing listed: 1,044 pipelines made
in play in 9.0 s of driver time, 1,118 draws left out, frames of 1,584 ms (present 1,500) and 1,425 ms (184) with
503 and 396 ms of waiting for pipelines. (A `cargo test` with 4 jobs ran beside o1 for its first minute.)

Left at Most. All would be worth trying again if the preparation ran in the game's AppContainer, and with more notes
behind the prediction.

## Graphics pipeline libraries

`RX_VK_GPL=1` (an `attempt` switch, off by default) links a pipeline no list names from stage libraries instead of
compiling it whole, which is TotK Recomp's way for pipelines never seen. Its first start makes every program's
libraries before the title: run o3 (the opening, 170 s) was still at it when stopped, "shaders 36355 of 43339, 31% of
all, about 8 min left", so 10-12 minutes on this PC with the driver cold for them; at the build it would meet the same
split cache as All. Not measured further.

## Ruled out, and why

- **Predicting TotK's pipelines from its shader archives' own data.** A `.bfsha` variation names its programs' stages
  and their option values, not the draw state a pipeline is made of: the vertex layout comes from each model's
  vertex buffers (bfres), the targets and blend from the render pass and material at run time. The renderer's
  prediction (All) already takes what can be had: each program's own module inputs and outputs, filled in from the
  notes.
- **A background pre-compile at start.** Longshot has it (`RX_VK_PREPARE_BACKGROUND=1`: what the notes name before
  the title, the other programs translated behind the game); for TotK every program is translated before the title
  anyway (at the build, or 44.6 s at the first start), and a pipeline no list names cannot be built in the background
  before it is first drawn. The notes' pipelines are loaded when the game makes their program (`RX_VK_LOAD=create`,
  the default on a GPU with mesh shaders), from the pipeline cache the preparation filled.
- **Programs translated in play after a preparation** (136 in p2 and p3, 133 in run t1): programs whose stages are
  not in the shader list (the state list says "222 with stages not in the seed"), so neither the preparation nor a
  list can translate them before the game hands them over. They are kept in the program cache once translated: the
  next start translated 3 (run t2, none of them t1's). They cost 270 ms of translation in a run, at the title and when
  the world appears. Where their stages come from (an archive the census does not read, the upgrade pack's RomFS,
  shaders the code makes) is not found yet.

## What is left

- Whether `totk_build.ps1` should prepare by default (`-Prepare`): with the store fix a prepared build is what the
  first start uses, the first start then takes 0.2-0.5 s instead of 44.6 s, and a build after a change to the
  translator takes 40-60 s longer. A decision for the orchestrator (the script is shared by every worktree).
- **Pipelines play has never met** are what stutters now: the opening from no save made 1,044 in play (9.0 s of
  driver time, frames up to 1.6 s). Only a list covers them: the store grows with every session played and every
  build gathers it, so the user's own play (`work\profile-play`, whose game folder is `work\game` of main) feeds the
  next build. A longer scripted tour (title, opening, the Sky Islands, the surface, a shrine, the Depths) gathered
  into the store with `LONGSHOT_PIPELINE_STATES` would cover a first session, as Longshot's pipeline tour does for
  Ocarina of Time; this branch has no route for one.
- **The preparation runs outside the game's AppContainer**, so what it compiles into the driver's cache is lost to
  play on AMD (All above) as on NVIDIA. Running `--prepare-shaders` confined like the game (`build-core`'s Windows
  sandbox, the same grants as a start) would let the build's pipeline work count; then All and the stage libraries
  could be measured again.
- The ~133 programs per first session that the census misses (above).
- The title's hitch at about present 170 (275-386 ms in every run, warm or cold: a wait for a pipeline and a
  translation together of about 100 ms each, the rest not in the trace's columns).
- A cold-driver measurement of the list's effect (needs the shared AMD caches cleared, which this branch did not do).
