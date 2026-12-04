# Branch fix/prepare2: the stutter fix/prepare left

Continues [branch-prepare.md](branch-prepare.md). All runs on this PC's RX 9070 XT (AMD driver 26.11.2), 16 cores,
the branch being `main` at c3117c80 plus the commits below.

## 1. The build's pipelines now count for the confined game (AMD)

**What was wrong.** AMD's Windows Vulkan driver keeps its own shader cache (PAL archive files, `<program hash><device
hash>.parc`, one per program) under the process's `%LOCALAPPDATA%\AMD\VkCache`, found through the shell's known
folder, not the `LOCALAPPDATA` variable. For a process in an AppContainer that folder is the container's:
`%LOCALAPPDATA%\Packages\longshot.game\AC\AMD\VkCache`. The game runs confined, the preparation
(`--prepare-shaders`) unconfined, so every pipeline the build compiled (the played list's, the compute pipelines, Compile
shaders "All"'s predictions) went into the user's own `AMD\VkCache`, which the game never reads, and was compiled again
in play. The archive's name depends on the program (each worktree's `longshot-game.exe` has its own) and not on the
container: the same names appear in both folders.

**The change** (`build-driver/src/shaders.rs` `confined_driver_cache`, `build-core/src/sandbox_windows.rs`
`container_folder`): the preparation's run is given `AMD_VK_PIPELINE_CACHE_PATH`, AMD's own switch for that folder
(its name is in `amdvlk64.dll`), naming `<the container's folder>\AMD\VkCache`, the folder the confined game already
uses. The container's folder comes from `GetAppContainerFolderPath` (the container's profile made first, as a start
makes it). Not when `HOS_SANDBOX` is off (the game then uses the ordinary folder, as the preparation does), not when
the player set `AMD_VK_PIPELINE_CACHE_PATH` (the game gets theirs too), not with `LONGSHOT_PREPARE_DRIVER_CACHE=0`.
Other drivers ignore the switch. The build's log says `shaders: the driver's shader cache is the confined game's, ...`.
Nothing changes for the game: its own cache, and what the user's play put in it, stay where they were.

The first build with it wrote a new archive into the container's folder during the preparation (the first, fresh
worktree's: `5747B819...parc`, 13:24), and none into the user's folder.

**Measured.** The stretch is fix/prepare's (Continue from the pristine test save into Yamiyo Shrine, the same input
script, `RX_VK_FRAME_TRACE=1`), first starts after a build, with the build's list (main's played state list of 3,737
pipelines, copied into this worktree's game folder and gathered by the build) and Compile shaders "All":

- **The predicted pipelines are in the game's cache now.** The first start's sample of "All"'s predictions: `the
  driver's shader cache kept 30 of 32 predicted pipelines asked` (run a1), `32 of 32` (c1, o1), where fix/prepare's
  o1 had `kept 0 of 32 ... so the predicted pipelines are compiled when first drawn on this driver`.
- **The first start builds what the build listed from the driver's cache.** Run a1's first start built the 3,016
  noted pipelines and 1,570 compute pipelines into its pipeline cache in 0.5 s (the compute ones 0.3 s); the
  preparation had needed 7.1 s for the same pipelines with the driver cold for this program's archive.
- **The build itself gains**: after a change to the translator (the code key, below) the preparation predicted and
  built its 25,963 pipelines in 25.6 s instead of 66.3 s, most of their SPIR-V unchanged and in the driver's cache.

| Run | What | >33 ms | >50 ms | >100 ms | Worst | Draws left out | Pipelines made in play | Programs translated in play |
|---|---|---|---|---|---|---|---|---|
| fix/prepare p3 | Continue, list of 740, no driver-cache fix | 13 | 1 | 1 | 359 ms | 140 | 1,165 (236 ms) | 136 |
| a1 | Continue, list of 3,737, All, driver-cache fix | 17 | 10 | 3 | 1,532 ms (title) | 408 | 4,078 (5,281 ms) | 136 |
| c1 | a1's build with the code key fix (below), `-Exclusive` | 1 | 1 | 1 | 269 ms (title) | 130 | 4,387 (1,187 ms) | 19 |
| fix/prepare o1 | the opening from no save, no list for it | | | | 1,584 ms | 1,118 | 1,044 (9.0 s of driver time) | |
| o1 | the opening from no save, c1's build, `-Exclusive` | 7 | 3 | 1 | 213 ms (title) | 54 | 1,255 (378 ms) | 0 |

("Pipelines made in play" counts what the first start builds from the list before the title too: 4,586 of a1's.)
a1 ran beside other agents' games and builds (before the queue's `-Exclusive`), its title frame took 1.5 s; c1 and o1
had the GPU and CPU alone. In o1 the opening met none of the predicted pipelines (`0 of the 25542 the preparation
predicted`): main's list most likely covers the opening by now (other agents' runs played it from no save), and its
pipelines came from the list. So **Compile shaders "All" still buys nothing measurable here**: its predictions now do reach play, but play
met none of them in these stretches; it costs 25-66 s at a build. Left at Most.

A true driver-cold number for the game is not possible here without clearing the shared caches; but the archive is per
program, and this worktree's `longshot-game.exe` had none in the container's folder before its first build, so a1's
first start was cold for everything the preparation had not put there.

## 2. The pipeline tour

`scripts\totk_pipeline_tour.ps1` plays seven capped legs, each a run of main's `totk_run.ps1` (`-Root` this checkout,
`-AfterPresents` at its last press plus 8 s, `-Exclusive` when asked) with an input script on the frame clock:

| Leg | Profile | What it does |
|---|---|---|
| opening | `profile-nosave` (its saves emptied first) | the title, New Game, A every 3 s through the scenes, the stick held between |
| shrine | test save, slot 1 (Yamiyo Shrine) | walking, the camera, the abilities' wheel (L and the right stick), attacks, the bow, the shield, the quick menus |
| kakariko | slot 2 | the inventory and its tabs and screens, the map and its screens (the Adventure Log), the quick menus, walking, a fight |
| field | slot 3 (Hyrule Field) | walking and running, attacks, the bow, the abilities |
| tower | slot 4 (Lookout Landing) | the Skyview Tower's launch, the paraglider twice, walking, the menus |
| night | slot 5 | walking, a fight, the menus |
| depths | slot 6 | walking, a fight, the quick menus, the Depths map |

Every run adds the pipelines it made to the game folder's state list (`cache\longshot_pipeline_states.bin`); the next
build gathers it into the played store it prepares from (fix/prepare's `PlayedLists`), and the tour keeps a copy in
`work\pipeline-tour\` for a game folder built from nothing (`LONGSHOT_PIPELINE_STATES`). The lists are made from the
game and stay on this PC. Rerun the tour after a change to the translator or the renderer's draw state, or a game
update; about 25 minutes for all seven legs when the GPU queue is free. Its summary prints each leg's pipelines made
in play, programs translated in play, frames over 50 and 100 ms, the worst frame and the draws left out.

**Measured.** Tour 1 ran all seven legs on c1's build (beside other agents' games: frame times noisy, counts not):

| Leg | Pipelines made (ms) | Programs in play | >50 ms | >100 ms | Worst | Draws left out |
|---|---|---|---|---|---|---|
| opening | 1,345 (2,046) | 1 | 6 | 2 | 225 | 263 |
| shrine | 1,479 (3,102) | 2 | 5 | 4 | 262 | 311 |
| kakariko | 2,963 (3,857) | 22 | 13 | 6 | 238 | 815 |
| field | 2,859 (13,835) | 13 | 22 | 12 | 1,028 | 4,440 |
| tower | 3,212 (1,433) | 0 | 10 | 3 | 226 | 170 |
| night | 3,089 (3,826) | 0 | 16 | 11 | 307 | 410 |
| depths | 2,257 (5,469) | 2 | 13 | 6 | 1,050 | 1,173 |

The build after it gathered 945 new pipelines (4,694 in the store). To stand for a new game folder with that list,
the game folder's caches were moved aside (`work\cache-tour1`) and the game built again: its first start built the
list's 3,967 pipelines and 1,582 compute pipelines before the title. Tour 2 then played two legs with the GPU alone:

| Leg | Pipelines made (ms) | Programs in play | >50 ms | >100 ms | Worst | Draws left out |
|---|---|---|---|---|---|---|
| field | 7,118 (4,359), 5,549 of them before the title | 0 | 14 | 6 | 304 | 292 (4,440 in tour 1) |
| depths | 2,339 (598) | 0 | 4 | 3 | 280 | 195 (1,173) |

The draws left out fell by 85-93 % and no program was translated in play; the worst frames are the title's (field
present 230, depths 198). The driver's cache for this program held tour 1's pipelines by then, so the times are warm
ones; the counts of draws left out and of programs are what the list changes.

## 3. The programs the census misses

**Where they came from.** A run with `RX_VK_DUMP_STAGES` (each stage the renderer reads, as `<key>.bin`: its 0xd8
control bytes and its code area) after run a1 wrote 506 stages; compared byte for byte with the build's shader list
(`work\branch-tools\unseeded.py`, not committed): 290 were in the list as they were, **184 had their code in the list
and a control section that differed only in its last 8 bytes, +0xd0**, and 32 were in no list at all.

- **+0xd0 is a pointer the game relocates when it loads a shader archive.** In the archive (and so in the census)
  it is a small offset (0x52, 0xa7, 0x13d, ...; zero in 23,773 of the list's 27,984 stages), in the game's memory an
  address of that run's heap (`0x7ffe3f41f7`...). The renderer reads the control only up to +0x68, but it hashed all
  0xd8 bytes into the stage's key: every stage with such a pointer had a key in play that no census could know, and
  one that moves with the heap's layout. So the build's preparation translated those programs under one key and play
  asked for another: about 136 programs translated in play in every first session, a state list that named them by
  keys the next build could not find (the build's `392 with stages not in the seed`), and the program cache keeping a
  copy for each heap layout.
- **The fix** (`gpu/vk/vk_shader.cpp` `code_key`): the key hashes +0xd0..+0xd7 as zeros. The census lists each stage
  with those bytes zeroed too (`build-assets/src/census.rs` `CONTROL_RELOCATED`), so a stage that two archives name at
  two offsets is one stage. With the key fixed, 474 of the 506 stages are in the list (`zeroed.py`). Test:
  `tests/test_code_key_relocated.py` (fails on `main`: the pointer changed the key). Run c1 against a1: programs
  translated in play 136 to 19, frames over 50 ms 10 to 1.
- **28 of the 32 others are in the game's program image.** `image.bin` (the executable's code and data) holds two
  BNSH files (at 0x3b01000 and 0x3b08000 of TotK's image, 28 control sections): the SDK's and the engine's built-in
  shaders, which no RomFS archive has. The census now reads the BNSH files inside the program image as well
  (`census::census_with`; the build passes `work\...\image\image.bin`; its recipe is `census 3`, so the next build
  makes the list again: 23,979 programs from 27,962 stages, against 23,941 from 27,984). With it 492 of the 506
  stages are in the list. Of the 28 whose code is in the image, 18 have their control section there too and are now
  listed; the other 10 have only their code there (the control section the game hands over is made or copied
  elsewhere), so the census cannot pair them. Test: `census::tests::the_program_image_s_own_shaders_are_listed_and_a_relocated_pointer_makes_no_second_stage`.
- The last 4 are neither in the RomFS's archives nor in the image (vertex and fragment stages of 1-2 KB). Not
  found: possibly made or patched at run time.

A state list recorded before the key fix keeps the old keys of the stages with a pointer (those were never found by a
build anyway); what play records from now on is found. The pipeline tour below records them again.

## 4. The title's hitch

**What it is.** Every first frame of the title (present 166-174) takes 210-270 ms on this PC with the GPU alone
(c1: 269 ms, o1: 213 ms; 1.5 s in a1, beside other games), warm or cold. Its frame trace (c1, frame 166): **373 MB of
texture uploads in that one frame** (86 uploads, 179 textures made, `create_ms` 56, `uploads_ms` 82), `desc_ms` 186
of which `tex_lookup_ms` 138 (the textures looked up and made as the draws first bind them), `pipelines_ms` 24,
`programs_ms` 14, and 2 ms waiting for a pipeline or a translation. So it is not shaders or pipelines any more
(fix/prepare saw about 100 ms of each there): it is the title's textures (the title screen and the world behind it)
all made and uploaded on the replay thread in the frame that first draws them. It is ours (the renderer makes a
texture when a draw first binds it), but it is the texture path's, outside this branch's files: making a texture's
image and upload when the game hands the renderer its storage, on the texture threads, or drawing a not yet uploaded
texture as missing for a frame, would spread it. Left for the texture work.

`HOS_PROFILE=1` made no profile here: it tries `<game>\logs\profile-...` (the organized folder's `diagnostics\logs`
is what the sandbox grants) and says `could not make ..., so no profile` (`host/profiling.c`, `hos_organized_build()`
false at that moment). Not fixed on this branch; `HOS_PROFILE_DIR` is not used by it.

## What is left

- **NVIDIA.** The same split must happen with NVIDIA's cache (the renderer's `precompile_built_write` says the
  preparation's pipeline cache does not answer the play process there). NVIDIA's Windows driver keeps its cache in
  `%LOCALAPPDATA%\NVIDIA\DXCache` of the process's known folder; whether `__GL_SHADER_DISK_CACHE_PATH` moves it for
  Vulkan on Windows was not tested (no NVIDIA GPU here). If it does, `confined_driver_cache` can name that too, and
  `precompile_built_write` could then let a preparation's marker stand on both drivers, so the first start would not
  build the list again (0.5 s here on AMD now, so little to gain on AMD).
- **Compile shaders "All"** is still not worth its 25-66 s: its predictions reach play now (32 of 32 sampled), but
  the stretches here met none of them. Worth measuring again on a stretch the list does not cover (a new region, a
  shrine never visited), where predictions would be the only cover.
- **The title's hitch** (210-270 ms with the GPU alone) is the title's textures, 373 MB uploaded in one frame
  (section 4): the texture path's work.
- **14 stages** of 506 met are still not in the list: 10 whose code is in the program image but whose control section is not, 4 found nowhere (section 3).
- **Old state lists** keep their pre-fix keys for stages with a relocated pointer (the build's `378 with stages not in
  the seed` comes from main's list copied in here); they fall out as the tour and play record them again. A cleanup
  that drops records the census cannot find is possible but not done.
- **The tour's legs** are blind input scripts: whether each did what its row says (an ability taken, the tower's
  launch) was not checked on screenshots; `-Shots` through `-Env` is not wired, run a leg alone with
  `totk_run.ps1 -Shots` to look. The opening leg presses A every 3 s and may skip text a player would read; the
  pipelines are the same.
- `HOS_PROFILE=1` does not work in an organized game folder under the sandbox (section 4).

## Commits

See `git log main..fix/prepare2`. The fix of `hos_mem.c`'s freed regions (main's f970c1d7, bdedb4b9: TotK's panic Blood
Moon at loads) was cherry-picked in for the tour, as the orchestrator asked.

## Tools (not committed, `work\branch-tools\`)

`hitch.py <run>` (a run's log and frame trace: frames over 33/50/100 ms, the worst, draws left out),
`unseeded.py` and `zeroed.py` (a run's dumped stages against the shader list), `image_probe.py`, `image_magic.py`
(the missing stages in the program image).
