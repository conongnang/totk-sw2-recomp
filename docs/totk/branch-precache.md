# Branch fix/precache: pipeline precaching, TotK Recomp's way

What this branch measured about in-play stutter, and what it changed so that a release carries a pipeline list as TotK
Recomp's release carries its shader list. All runs on this PC's RX 9070 XT (AMD driver 26.11.2), 16 cores, `-Exclusive`,
the branch being `main` at 51248866 plus the commits below.

## How it was measured

The stretch: Continue from the pristine test save (Lookout Landing's Skyview Tower, slot_01), the tower's launch, two
glides over Central Hyrule, two walks with camera turns, about 170 s (10,300 presents), with `HOS_INPUT_FRAME_CLOCK=1`
and `RX_VK_FRAME_TRACE=1`, in a throwaway profile (`work\profile-pc`, the test save copied in by `-Pristine`). The
script, `work\branch-tools\precache\measure.ps1` (not committed: input script
`22:A,26:A,30:A`, `68..74:A` the launch, the tour's glide block at 82 s and 96 s, its walk block at 112 s and 136 s).
`work\branch-tools\precache\hitch.py` reads the frame trace: frames over 2x the median (33 ms), over 50 and 100 ms,
the worst, and each long frame put to the largest of: pipeline (`pipe_wait_ms` + `pipelines_ms`), in-draw (`draw_ms`
over its median, less those: pipelines and compute pipelines built inside the draw path), program (`translate_ms` +
`programs_ms`), texture (uploads, creates, the texture frame), memsync, GPU, game (`game_ms` over its median; read as 0
in these runs), other (no column holds a quarter of the excess). "Compiled in play" sums the play files' `compiled`
counts (pipelines the driver compiled, not found in a cache).

**A cold driver cache for a run without touching anyone's.** AMD's driver honours `AMD_VK_PIPELINE_CACHE_PATH` in the
confined game too; a new folder inside the container's own folder
(`%LOCALAPPDATA%\Packages\totkns2e.game\AC\AMD\VkCache-precache-<run>`, which the AppContainer may write) is cold for
that run only. For a prepared run the same variable was set for the build, so the preparation filled that folder and
the run read it (as `confined_driver_cache` does for the real folder). The folders were deleted afterwards. The game
folder's own lists (notes, state list, play files, `longshot_computes.bin`) were moved aside between runs
(`work\cache-f1`, `work\cache-p1`), and the builder's played store of this worktree held nothing from other runs.

- **F1, F2: a fresh player** (a public release today): the programs prepared at the build, no pipeline list, no notes,
  the driver cold. F2 repeats F1 (its first start also prepared again, 1.4 s, because `longshot_prepared.bin` was moved).
- **P1: a release with the list**: the list (below) in the tree as `assets/pipeline_states/6fc84352f8ff2990/tour.bin.xz`,
  built with this branch (the builder ships it first), prepared into a cold driver folder, then the same stretch.

## Measurements

| Run | >33 ms | >50 ms | >100 ms | Worst | In the world (presents 2,400 on): >50 / >100 / worst | Draws left out | Compiled in play | Pipeline wait |
|---|---|---|---|---|---|---|---|---|
| F1 fresh, no list | 72 | 54 | 27 | 2,244 ms | 32 / 13 / 393 ms | 16,789 | 1,486 (62.4 s of driver time for 1,632 made) | 2,152 ms |
| F2 fresh, no list | 78 | 54 | 26 | 2,072 ms | 32 / 14 / 1,519 ms | 13,496 | 1,564 (57.5 s for 1,728) | 2,253 ms |
| P1 release list | 18 | 10 | 3 | 201 ms (title) | 4 / 1 / 105 ms | 1,003 | 32 | 28 ms |

Where F1's long frames came from (frames over 33 ms, by largest cause): in-draw 23 (10.7 s of excess), pipeline 12
(1.5 s), game 13 (0.4 s), program 2, texture 2, other 20 (1.6 s, frames next to the bursts). The worst are at the title
(present 173: 2.1 s) and where the world appears (presents 2,291-2,301: 2.2 s, 1.2 s, 1.4 s, 0.5 s with 300-500 ms of
pipeline waits and 1,264-1,351 draws left out), then every new view while gliding (presents 5,003-5,076: 100-393 ms). In
P1 the in-world long frames are 4 (two with 21-48 ms of pipeline wait, one 105 ms with nothing in any column); its title
frame (201 ms) is texture uploads. P1's first start built the list's 3,944 noted pipelines and 130 compute pipelines in
0.3 s (from the driver folder the preparation filled: 15.0 s at the build with the driver cold), so the start-up screen
barely shows it.

**So the stutter of a fresh install is pipelines compiled in play** (about 1,500 in this 3-minute stretch, 60 s of
driver time on a fast CPU), and the list removes almost all of it for what the list covers. Texture uploads, the
memory sync and the game's own frame are not a cause at this scale here (no long frame in P1's world over 105 ms).
**Caveat**: the list holds the pipeline tour's tower leg, so this stretch is in it; a place no recorded play reached
still compiles in play (F1 is what that costs). The list grows with each tour and each release.

## What changed

1. **The builder ships a release's list for TotK's build** (`build-assets` `pipelines::gather_with`, `build-driver`
   `PlayedLists`): for a game the tools ship no Ocarina-of-Time lists for, the tools' `assets/pipeline_states/<build id
   16 hex>/` (a sources folder laid out as `assets/pipeline_states/` is: `tour.bin.xz`, `contrib/*.bin.xz`) is merged
   first into the game folder's `longshot_pipeline_states_shipped.bin`, in its recorded order (the title's first), then
   this PC's played store; it is not written into the store. The build says `the release's pipeline state list: N
   pipelines, M in all with this PC's play`. Test: `pipelines::tests::a_release_s_list_for_the_build_ships_first_and_stays_out_of_the_store`.
2. **The release carries the list from outside the repository** (`scripts/totk_pipeline_list.py`,
   `scripts/release_github.py`): `totk_pipeline_list.py make` merges the lists this checkout and its worktrees hold
   (each builder store's `played.bin`, each `work\game\cache\longshot_pipeline_states.bin`, `work\pipeline-tour\`'s) or
   the ones named, version 2, each pipeline once, and checks it (`check`: a whole version 2 list, every record as the
   game writes one: counts and flags in range, a compute record its key alone, nothing twice, at most `COMPUTE_MOST`
   compute programs, at most 64 MB); it writes `work\release-list\totk-pipeline-states.bin.xz` and its note `.md`.
   `release_github.py build` fetches the two from the GitHub release `pipeline-states` (`gh release download`, the
   workflow's own token; or `--pipeline-states <file>|none`), checks the list, and writes the source archive again with
   them added as `assets/pipeline_states/6fc84352f8ff2990/tour.bin.xz` and `tour.md` (the pax header with the commit,
   which from-source checks, kept). Missing, unreadable or refused: a warning, and the release ships none, as before.
   `.gitignore` keeps that folder out of git; the publish filter drops `assets/pipeline_states/` anyway. The workflow
   needs no change (its `GH_TOKEN` is set). Test: `tests/test_totk_pipeline_list.py` (the check, the merge, the archive,
   the fetch's fallbacks).
3. **The preparation fills the confined game's NVIDIA cache too** (`build-driver` `shaders::confined_nvidia_cache`):
   as fix/prepare2 did for AMD, the unconfined `--prepare-shaders` run gets `__GL_SHADER_DISK_CACHE_PATH=<the
   AppContainer's folder>\NVIDIA`, so NVIDIA's driver files what it compiles in `<container>\NVIDIA\GLCache`, the folder
   the confined game's driver uses, and the first start's build of the listed pipelines finds them instead of compiling
   them again. Not with `HOS_SANDBOX` off, `LONGSHOT_PREPARE_DRIVER_CACHE=0`, or a folder the player or Steam named.
   **Not run on NVIDIA** (this PC is AMD): whether NVIDIA's Windows driver adds `GLCache` under the named folder as its
   Linux driver does is taken from `pcache_load.h` and upstream's 9d65c66c; a reporter's log line `shaders: NVIDIA's
   shader cache is the confined game's` followed by a first start's `precompile: ... built ... in <a few> s` would
   confirm it. Test: `shaders::tests::the_preparation_compiles_into_the_confined_game_s_nvidia_cache`.

## What TotK Recomp does and what this port already had

| TotK Recomp | Here |
|---|---|
| A shared shader list kept outside the repository, put in the release archive | The list above, a release asset, added by `release_github.py` (this branch) |
| The setup's `prepare_shaders.py` + `totk.exe --prepare-shaders`, title/menu first | The setup's build runs `--prepare-shaders` (`build-driver` `shaders.rs`): `state_list_prepare` notes the shipped list's pipelines in its order (a tour's list starts at the title), `precompile_warm` builds them and the compute pipelines into the pipeline cache and the driver's (into the confined game's folder: AMD since fix/prepare2, NVIDIA this branch) |
| Driver crash on a variant: `--warm-shaders` again, up to 3 times, skipping what the journal names | The builder's supervisor (`build-driver` `supervisor.rs`, `--prepare-journal`/`--prepare-skip`) starts the preparation again without the shader the driver died on |
| `--warm-shaders` when the driver cache was evicted | `notes_lost_by_driver` samples 48 noted pipelines at each start that would load at create; lost: the warm runs again before the title. A new `longshot-game.exe` (an update) makes AMD's archive name new, and the renderer's change makes the builder prepare again, into the new archive |
| A boot prewarm behind a loading panel | The first start after a preparation (no `longshot_pipelines.bin.built` marker) builds every noted pipeline and the compute pipelines on worker threads behind the start-up screen, counted (`start_steps`, `precompile_warm`'s progress); later starts load each program's noted pipelines when the game makes it (`RX_VK_LOAD=create`) |
| New keys every 2 s, rebuilt next start | Each new pipeline is appended to `longshot_pipelines.bin` and `longshot_pipeline_states.bin` and flushed at once (`note_pack::append`, `state_record`): F1 was killed (`Stop-Process`) and its 1,167 state records were all there |
| `pipe_save_quiet`: autosave after 3 s without a build and 30 s since the last, or 120 s | What play builds goes into a play generation that a save swaps out and writes on its own thread every 300 presents once 32 are new (`vk_replay.cpp`, `play_cache_save`): at most about 5 s of builds lost to a crash, and builds never wait on a save off Intel (`pcache_fetch_lock_on`). F1's eight play-file saves (presents ~400, 2,500, 3,100, 5,100, ...) are not next to its long frames. Left as it is |

## The list (what a release would carry)

Made on 2026-12-07 by `totk_pipeline_list.py make` from 7 lists on this PC: main's two builder stores (`work\localappdata\
Longshot\...\played.bin`, `...\TotK NS2E\...\played.bin`), the fix/camcrash and fix/ultrahand worktrees' stores, and the
game folders' own state lists of main, fix/camcrash and fix/ultrahand (this worktree's own left out so P1 measured a
list made before its runs). Recorded by this port's renderer while the game was played: the user's play, the agents'
runs and the pipeline tour's seven legs.

- 5,856 pipelines: 5,745 graphics (none recorded as a mesh draw), 111 compute programs; 2,325 program variants; 3,232,524 bytes unpacked (version 2, 552-byte records), 66,584
  bytes as xz.
- At the preparation: 5,192 of the 5,745 noted, 3,944 distinct pipeline keys; 553 not noted because 459 of their
  programs' stages are in no shader list (records made before fix/prepare2's code-key fix, keyed by a relocated
  pointer). A list made from a fresh tour after that fix would be cleaner and hold more.
- Each graphics record: the stages' code keys (4 x u64: 64-bit hashes of each shader's 0xd8-byte control
  section, its relocated pointer zeroed, and its code), the program variant's hash (u64 of the texture answers), the
  mesh flag, topology, target count, sample count, depth flag and depth NVN format, 8 colour and 8 view NVN formats,
  8 blend words, 16 vertex attribute formats, the attribute count, 16 strides and 16 divisors, the blend enables,
  channel mask, polygon mode, depth clamp, alpha to coverage, and up to 24 texture answers (stage, descriptor, image,
  type) and 32 question bytes. Each compute record: one u64 code key, every other byte 0.

**Facts for the "made from game files" question** (the user decided to ship it; AGENTS.md's rule is about git, and the
list stays out of git): the file holds no byte copied from the game (no shader code, control section, texture, model or
text). It holds 64-bit hashes of the game's shader bytes, which identify a shader only to someone who has those bytes
(the player's own `longshot_shaders.bin`, made from their dump), and the render state values (NVN format numbers, blend
and vertex layout) the game asked the GPU for while running, observed by this port's renderer. It is derived from
running the game, as Longshot's contributed lists for Ocarina of Time and TotK Recomp's shader list are; it cannot be
turned back into any game content. The coordinator checked that MacNativeGames' Switch 1 list matches none of this
build's shaders, so the list must be this port's own.

## What is left

- **Upload the list** (the maintainer; nothing was uploaded): `python -I scripts/totk_pipeline_list.py make`, look at
  the note, then `gh release create pipeline-states --repo conongnang/totk-sw2-recomp --prerelease --title "Pipeline
  list" --notes "TotK NS2E's pipeline list (keys and draw state, no game data), carried by each release"
  work/release-list/totk-pipeline-states.bin.xz work/release-list/totk-pipeline-states.md` (later: `gh release upload
  pipeline-states --clobber <the two files>`). The next tag's workflow then carries it. Better first: run the pipeline
  tour on main again (`scripts\totk_pipeline_tour.ps1`, ~25 min) so the list holds post-key-fix records only, and
  more places.
- **NVIDIA**: item 3 unmeasured; and NVIDIA's driver evicts its shared cache past its size limit (`notes_lost_by_driver`
  covers it, with upstream's 9eebe07e fix coming in fix/upstream).
- **Places no list covers** still compile in play (F1's numbers): graphics pipeline libraries (`RX_VK_GPL=1`) remain the
  only route for never-seen pipelines; fix/prepare measured them at 10-12 minutes of first start.
- A full `release_github.py build` with a list was not run (an hour of from-source); the archive step is tested alone.

## Commits

See `git log main..fix/precache`. Tools (not committed): `work\branch-tools\precache\measure.ps1`, `hitch.py`.
