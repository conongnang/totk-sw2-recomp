# Branch fix/buildspeed: a shorter wait before the first start and after an update

Read from the code and the last player build on this PC (32 threads, RX 9070 XT, empty caches, 448 s). Nothing here was
run in the game or through a shader preparation: the times "after" are estimates unless a line says measured.

## The preparation (about 330 s of the 448)

**Fault.** The stage libraries (242 s) ran on 16 threads of 32 (`min(usable, 16)`), as did the noted pipelines; the texture
pipelines (17 s) were made alone on one thread before the translation; the bar stood still through the libraries.

**Changed.** The libraries, the state list and the noted pipelines run on as many threads as the translation
(`prepare_cpus`, bounded by free memory), not on Intel, whose driver compiles badly in parallel. The texture pipelines
are made on a thread beside the translation. The bar has a part for the libraries, and says `@@phase Preparing the
shaders for the graphics card`. `RX_VK_PREPARE_WIDE=0` is the old behaviour.

**Later, off by default** (`RX_VK_LIBS_LATER=1`). The recorded list names 2,252 of 44,000 variants; the libraries of the
rest serve only a draw nobody recorded. With the switch the preparation makes the named ones and play makes the rest:
1 to 4 threads below normal priority, first those of the programs the game has just created, then the rest at half a
thread's time, not in a load nor the first minute. `cache/longshot_libraries_later.bin` keeps what is done across
starts, a library the driver died in twice is left out. Without graphics pipeline libraries, on Intel's compile gate or
with Compile shaders on All, nothing is left. The risk: a new place in the first hours reaches a program before its
libraries are there, and its draws are left out for longer. Only a run can say how often, so it is off.

Eight renderer checks that cut code out of `vk_draw.cpp` were given the new names; what they check is unchanged.

**Not proven.** All times; that the AMD driver scales past 16 threads (cores are 16: the gain is SMT's); the memory with
32 threads; everything of the later mode in play. `tests/test_libraries_later.py` checks the record, the order and the
bar without a driver; the bar's part cannot be compiled against the old header, so it has no failing "before".

**Left as it is.** The caches are written twice (0.8 and 0.9 s): the first write saves the work if the noted pipelines
crash. The preparation did *not* start beside the compile in that build: on Windows the early start does nothing
(`Early` needs the driver program linked early). Longshot 297126113 adds it (30 files): it would fill only the 23 % of
the compile's CPU time that was idle, needs 9.5 GB free beside the compilers, and no Windows PC was tried. Left out.

## The compile (94 s)

No big unit runs alone at the end: `vk_draw.cpp` (25 s) starts first, the end is many small units. The CPUs were 77 %
busy. The host and renderer were about 200 of the 590 units and a fifth of the CPU time.

**Changed.** With `LONGSHOT_OWN_OBJECTS=1` in the environment of `scripts/release_github.py build` the release's prebuilt set
also holds `host/`'s, `game/`'s and `gpu/vk`'s own objects, built for x86-64-v3; a player's build takes them by their keys.
The files with the version line (`version.c`, `vk_version.cpp`) and an upscaler's file are still compiled. The game's units
stay native. One set is enough: neither side has code for AVX-512 or a named CPU; v3 loses the compiler's tuning only.
What that costs in frame rate is not known, so it is off by default. `LONGSHOT_OWN_OBJECTS=0` in a player's build refuses
them. Nothing in the set comes from the game: it is made with no game there.

Measured here (`--jobs 3`, other lines building): the set is 512 objects, 49 MB, 7.5 MB packed, and no file of it that
comes from our own code names a folder of this PC. A first game build with it compiled 395 of 907 units (590 for the last
player): the 386 of the game and 9 small ones (15 s of one CPU, 11 of them `table.c`). The same build then with
`LONGSHOT_OWN_OBJECTS=0` compiled the other 195: 339 s of CPU time, 113 s on three compilers, against 1,836 s for the game's.
So the set takes a sixth off the compile's CPU time, about 14 s of the 94 s on this PC, and all of an update's compile where the
game's units did not change. `a_release_s_own_objects_are_asked_for_as_they_were_made` checks the flags of both sides.
A set made by `from-source` itself was not tried, only one by `longshot-packager` in this tree.

**Taken.** Longshot d14f77e5f: a file saved while its unit waits is no longer stored under its old key (test fails before).
e8e5deb81 (shared unit keys) is already here.

**Left out.** 0e6f164bd (lifted code 12 % smaller): it moves the context pointer, changes the module's ABI and puts the hot
units through ThinLTO at the link, and touches every hook that enters lifted code. It saves lift time (19 s here, 23 to
46 % by its own numbers), not frame time. It wants a line of its own with runs. db873b3d6 (old caches let go after an
update) saves disk, not time.

## An update

| What a release changes | What a player does again | Now |
|---|---|---|
| The version line | 2 small files, 2 links; the preparation's record is of `longshot_vk.dll` whole, so a rerun | the same |
| `host/`, `gpu/vk` code | those files, compiled | nothing, with the release's own objects |
| `gpu/vk` headers (each release so far) | most of the renderer | nothing, with the release's own objects |
| The lifter, `builder/rt` | the units whose text changed | the same |
| The translator's sources (`eden`, `sirit`, `vk_shader.cpp`, `vk_bank.cpp`, `vk_state.h`) | every program and library: the whole preparation | a line in `gpu/vk/shader_stamp_same.txt` keeps them, where the programs are the same |

- 0.5.2 changed the translator's sources only by a crash fix (a `try` around freeing memory), and every player prepared
  44,000 programs again for it. `shader_stamp_same.txt` names a state of the sources by its stamp and the earlier one it
  translates as. It holds for that state alone: the next edit has a stamp no line names. The build logs `the shader
  translator's stamp: ...`. The list is empty: whether this wave's translator changes are such is for the merge to say.
- The record's key was not narrowed. A rerun with the same stamp finds the programs and libraries done and costs the
  state list and the noted pipelines (some 15 to 30 s, estimated). Every release so far changed `gpu/`, so leaving the
  version line out would have saved no player a rerun, and a key without the renderer could keep stale pipelines.

## For the setup's bar

The parts' seconds of a first build here: read 1, lift 19, compile 94 (about 80 with the release's own objects), finish 2,
preparation 330 (about 60 to 80 with `RX_VK_LIBS_LATER=1`). Inside the preparation `@@progress` now moves over all of it, weighted;
`@@counts` and `@@phase` are as before. An update without a translator change: preparation about 30.

## For the runs

One game folder made with `-NoPrepare`, copied per case with an empty `cache\`. Each case has a new folder for the store
and the driver's cache, and no other work on the PC:

```powershell
$c = '<worktree>\work\case1'; New-Item -ItemType Directory -Force $c\drv, $c\store, $c\lad | Out-Null
$env:LOCALAPPDATA = "$c\lad"; $env:LONGSHOT_SHADER_STORE = "$c\store"; $env:AMD_VK_PIPELINE_CACHE_PATH = "$c\drv"
$env:RX_VK_PREPARE_WIDE = '0'      # case 1: as before. Case 2: unset. Case 3: unset, and RX_VK_LIBS_LATER = '1'
Measure-Command { & .\target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev prepare $c\game 2>&1 | Tee-Object $c\prepare.log }
```

1. Compare in the logs: `warmed N stage libraries ... on T threads in S s`, `texture pipelines made before the game in N
   ms`, `precompile: ... on T threads`, and the peak memory.
2. Cases 2 and 3 in play (the same variables set, `RX_VK_FRAME_TRACE=1`): the three-minute stretch of
   [branch-precache.md](branch-precache.md), then ten minutes in places the list does not name (a cave, a shrine, the
   Depths). Compare frames over 50 ms, draws left out, the frame rate with and without the threads (`RX_VK_LIBS_LATER_REST=0`
   stops the rest), and read `stage libraries in play: N programs done`, `... N programs left`, `... N saved`. Start a
   second time: the count goes on from where it was.
3. The release's own objects: `LONGSHOT_OWN_OBJECTS=1` for `longshot-packager compile --work work\set-work --root .
   --third-party-objects work\set`, then `scripts\totk_build.ps1 -NoPrepare` with `LONGSHOT_THIRD_PARTY_OBJECTS=<set>`, once
   as it is and once with `LONGSHOT_OWN_OBJECTS=0`. The frame rate and CPU time of both, `-Exclusive`, three alternating pairs.

`tests/run_all.py --changed main`: 331 passed, 9 failed, 16 skipped (Linux only). Seven of the nine were the checks named above,
corrected since; `test_jobs_wait_runs_queued.py` and `test_pipeline_cache_save.py` ran out of time beside the builds. All nine
pass alone. The record of the later libraries is a cache file that goes with `longshot_prepared.bin` when a game folder is seeded
from another (`dev_runtime.rs` `SHARED`; its test found it missing). The crates `build-compile`, `build-driver` and `longshot-builder`
pass; `settings_writes_are_coalesced_and_never_wait` failed once in a loaded run and passed in the others.

## The parts' times (32 threads, RX 9070 XT, first build)

| Part | Before | After, defaults | After, both switches | |
|---|---|---|---|---|
| Read, lift, finish | 22 s | 22 s | 22 s | unchanged |
| Compile | 94 s | 94 s | about 80 s | from measured CPU time |
| Texture pipelines | 17 s | 0 to 5 s | the same | estimate |
| Programs | 52 s | 52 s | 52 s | unchanged |
| Stage libraries | 242 s | 180 to 240 s | about 12 s, the rest in play | estimate |
| Noted pipelines, caches | 15 s | 13 to 15 s | 13 to 15 s | estimate |
| All | 448 s | 360 to 430 s | about 185 s | estimate |
