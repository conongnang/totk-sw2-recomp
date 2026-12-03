# Progress

The current state of the TotK Switch 2 port, newest first within each part. Update it with every milestone and every
finding a later agent needs.

## Milestones

| # | Milestone | State |
|---|---|---|
| M0 | Fork set up: Longshot `b4d56f52`, toolchain, the stock builder builds from source | done (2026-12-03) |
| M1 | The builder reads TotK's .nup, lays out its image, lifts, compiles and links a game folder | done (2026-12-03): a first build in 3 min 6 s |
| M2 | The game boots: leaves `nnMain`'s start, mounts the RomFS, reaches its first NVN calls | done (2026-12-03): with the jump-table fix it runs 150 s at 60 fps with no fatal (run `m2a`) |
| M3 | First frames presented: the boot logo / title screen drawn | done (2026-12-03): the boot texts, the title screen (Continue, New Game, Options, amiibo, ZELDA NOTES Setting) and, with no save, the opening cutscene and its first gameplay; since fix/textures every file texture draws right (run `v-title`, `v-open`) |
| M4 | Gameplay: a save loads and the world renders | done (2026-12-03, main after the four merges): Continue from the test save loads `slot_05` (Yamiyo Shrine) and the shrine draws from about 2,300 presents on, 60 fps, about 4,300 draws a frame (run `v-cont`). The open world itself is not seen yet (next step 1) |
| M5 | Playable: controller and keyboard input, audio, saves | partly: TotK's audio effects run (fix/audio), a manual save writes `slot_01` (run `h9`); input only scripted so far; movies do not play (no decoder input) |
| M6 | TotK features: unlocked frame rate and resolution, the PC's settings | partly (fix/pacing): a steady 60 fps at the game's own interval 1 and speed (runs p1, p2); above 60 needs a real-time step (next step 5) |

## Now

- **State, 2026-12-03**: `main` has the four fix branches merged (`fix/textures`, `fix/host`, `fix/gates`, `fix/audio`;
  the branches are kept, their worktrees removed). The three verification runs below (title, opening, Continue) are
  right at 60 fps with no fatal and no `unimplemented import` line. The build says `the host's functions: 662 HLE, 22
  NVN functions routed, 59 OS-facing imports stubbed` (531 / 160 at M1).
- **Frame rate and game speed, 2026-12-03**: TotK steps its clock by whole vsyncs (interval / 60 s a frame); shown
  at 60 fps whatever interval it asked, it ran at twice its speed. `host/nn_vi.c` `whole_vsync_game` shows it at its own
  interval, and since fix/pacing (Findings) its controller keeps interval 1: 60 fps at the right speed, until a hitch in play leaves it at 2 (30 fps; next-steps.md
  1.1). Above
  60 needs a real-time step: [next-steps.md](next-steps.md), part 1, with the plan for everything else to bring from
  TotK Recomp and Longshot.
- **Play it**: `scripts\totk_play.cmd` (or `scripts\totk_play.ps1 [-Fresh] [-Profile <name>]`) plays `work\game` in
  the profile `work\profile-play` (the user's own play: agents never use it), which gets a copy of the test save
  while it has no save of its own.
- **Next steps** (each stands alone; [next-steps.md](next-steps.md) has the whole plan):
  1. **The open world.** The test save's newest slot is a shrine. Load an older slot (the save list's cursor did not
     move with the d-pad's DOWN in `HOS_INPUT_SCRIPT`, runs g2 and g3 of fix/textures: try `LDOWN`, the stick, or
     `HOS_INPUT_LIVE` below) and check with `-Shots`: the terrain's CPU-filled ASTC arrays and the GPU-written textures
     the CPU reads back (grass maps, pick targets), which are now written back in the Switch 1 GOB.
  2. **Movies** (Adventure Log > Memories, the recipe below): the VP9 decoder is made and started but never gets input
     (Findings, fix/host). Log in `host/nn_os_sync.c` `wait_any` which holder wakes the movie shim's adapter thread
     (WaitAny at subsdk0 `0x83c5a4b8`; its holder at adapter+0x330 is the decoder's submission-ready event), and whether
     main's player calls `movie::Decoder::AcquireInputBufferIndex` (vtable +0x48); `HOS_VIDEO_LOG=1 HOS_HLE_STATS=1`.
  3. **The 707 shader programs that fail to translate** (Findings, fix/gates): TotK's own NVN 2 stages that Eden's
     Ampere-to-Maxwell lowering (`gpu/vk/eden/shader_recompiler/frontend/ampere/`) does not take: native ops `0x310`
     (183 vertex stages, 2 fragment), `0x886` uniform vote mode (34 fragment), `0x21a` (21 vertex), `0xa11` LEA with a
     constant carry (21 vertex), and 14 fragment stages without an unconditional EXIT. None was drawn so far (the frame
     lines say `0 failed`); they belong to material, cave and tree shader variations and object effects.
  4. **Audio**: find a scene that attaches a delay, standard reverb, biquad filter effect or buffer mixer (a run with
     `HOS_AUDIO_TRACE=1 HOS_AUDIO_LEVEL=1` through caves, the Depths, slow motion: the `added to mix` lines), then
     compare with `HOS_AUDIO_NO_EFFECTS=1`.
  5. M6: TotK's frame rate above 60 and its resolution (TotK Recomp's patches, `notes-host-plan.md`). 60 fps works
     (Findings, fix/pacing); a real-time step (TotK Recomp's set `realtime`) would write the frame-step producer at
     `0x80378468` and the global ratio at `0x82c3dd00`, both listed there.
- **Smaller open items**: the script system mod `system/text` (it owns `text.letterStep`) still starts on TotK and its
  hook requests are refused (hold script mods by their own sites in `api::loader::system`); `mkwvk_texture_decode`
  (`gpu/vk/texture_decode.cpp`, the mods' BNTX decoder) still reads the Switch 2 GOB and needs an `nx` argument before
  TotK mods use it; `nvnCommandBufferDownsample` of a multisample source is skipped by `copy_t2t`, and `ReportValue` as
  a ClearBuffer ends the render pass it falls in (TotK has called neither yet; their first call is logged); whether
  the title's green brush strokes should be that bright needs a console picture; `GetSaveDataSize` is reached only by
  game flow node `0xe3ff6789`, which no run reached; the hdr mod's PsychoV35 curve hook has no build gate;
  `build-driver/src/shaders.rs` still places the seed pipeline list when the tools have one. **Not checked on
  Ocarina of Time** (no OoT game folder here): `nn::movie` Initialize, IsInitialized and Finalize now stay lifted
  (`build-driver/src/hle.rs` `KEEP_LIFTED`) for any game whose modules define them, and a game that calls one of the
  newly implemented audio `Add*` functions now gets the effect.
- **Build.** Builder (after a change under `builder/` or to `gpu/vk/switches.def`, which `build-core/build.rs` reads):
  `python -I scripts/dev.py cargo -- build --release -p longshot-builder -j 16` (35 s incremental). Game:
  `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game <dump>.nup --out work\game --work work\build --root . --no-prepare-shaders --output text --jobs 8` (3 min
  from nothing; 15 s after a host-only change, about 2 min after a builder or game-crate change; pass `--jobs 8` while
  other agents build, 16 alone).
- **Run it with `scripts\totk_run.ps1`**, called with `&` from PowerShell (a hashtable for `-Env` does not pass through
  `powershell -File`): `& .\scripts\totk_run.ps1 -Name <run> -Seconds 120 [-Shots] [-ShotEvery 300] [-Profile
  profile-m1] [-Env @{HOS_NVN_STRICT='1'}]`. It refuses to start while a game runs, sets the profile, `--user
  work\user`, `LOCALAPPDATA=work\localappdata` and `HOS_WINDOW_NOACTIVATE=1`, writes the log to `work\run-<run>.err` and
  screenshots (`RX_VK_SHOTS`, game data: never commit) to `work\shots-<run>\`, and stops the builder by its PID after
  `-Seconds` (the game ends with it).
- **Profiles** (all under `work\`): `profile-m1` holds the opening's save, so the title shows Continue (the title is up
  at about 1,200 presents); `profile-nosave` for the opening (empty its `saves\` before each run: the opening saves);
  `profile-totk` holds the test save. Put the test save back before a run that needs it and after one that may have
  written: `rm -rf work/profile-totk/saves/save work/profile-totk/saves/save-work; cp -r
  work/saves/totk-current/save work/profile-totk/saves/save` (`work\restore-totk-save.sh` does that and compares).
- **Scripted input** (`host/nn_hid.c`): `HOS_INPUT_SCRIPT="<s>:<button>[/<ms>],..."`, with `HOS_INPUT_FRAME_CLOCK=1`
  its seconds are presents / 60, so a script holds across load-time differences; presses count with the window in the
  background. From the test save:
  - Continue: `22:A,26:A,30:A` (A on Continue opens "Select save data to load" with the newest slot, `slot_05` Yamiyo
    Shrine, highlighted; A asks "Load save data?"; A on Load). The world is up at about 2,200-2,400 presents.
  - A memory movie: `22:A,26:A,30:A,46:MINUS,49:L,51:LEFT,52:DOWN,52.5:DOWN,53:DOWN,53.5:DOWN,56:RIGHT,57:DOWN,58.5:A,61:A`
    (MINUS the map, L the Adventure Log, Memories, "View Memory" 04 "An Unfamiliar World",
    `Event/Movie/Dm_ZE_0004_PreRender.webm`; the decoder is made at about 3,600 presents).
  - A manual save: PLUS (inventory), R ten times to System, A on Save, UP, A (writes `slot_01`).
  - `HOS_INPUT_LIVE=<file>` (lines appended while the game runs are pressed when read) works only for a file in a
    folder the sandbox grants: put it in the shots folder (`-Shots`, `HOS_INPUT_LIVE=...\work\shots-<run>\live.txt`)
    and steer by the newest `vk_*.png`.
- How to start the game from an agent's shell without the script: `longshot-game.exe` alone refuses to start (it must
  be started by the builder, `host/hos_main.c` `started_by_builder`). Use a profile under `work\` (AGENTS.md) and the
  builder's `game` command: `LONGSHOT_PROFILE=D:\git\totk-sw2-recomp\work\profile-m1` (a folder with `profile.json`
  `{"v": 1, "name": "m1"}` and `saves\`), `HOS_WINDOW_NOACTIVATE=1`, then `longshot-builder.exe game
  work\game\longshot-game.exe --user D:\git\totk-sw2-recomp\work\user`, its stderr to a file under `work\` (the game's
  log lines all go there). Cap the run and stop the builder by its PID: the game is in the builder's kill-on-close job.
- **Pass `--user` as well as the profile.** The profile takes only the saves and settings; the user folder (cache
  storage, logs, recordings, mods' stores) stays `%APPDATA%\Longshot` without `--user`. The first run had no `--user`:
  it made empty folders there (`cache`, `logs`, `modcache`, `modstore`, `nfc`, `recordings`, `screenshots`), an empty
  `longshot_mod_items.txt` and `cache\0\storage\CacheStorageInfo.dat` (24 bytes), all new at 18:47-18:48 on
  2026-12-03; `save\` and `save-work\` (OoT's saves) were not touched. They were left for the user to remove.
- From the Claude desktop app's shell, `%LOCALAPPDATA%` is the app package's redirected folder (MSIX), and the builder's
  sandbox stops the start (`%USERPROFILE%\AppData\Local\NVIDIA\DXCache could not be granted to the AppContainer (error
  1920)`). Setting `LOCALAPPDATA=D:\git\totk-sw2-recomp\work\localappdata` for the builder's process keeps the sandbox
  on and the game starts; the builder's cache and shader store are then under that folder too. The game runs confined:
  a file a switch names (`HOS_AUDIO_DUMP`, `HOS_INPUT_LIVE`, `RX_VK_DUMP`) must be in a folder it may write
  (`work\user\logs\`, the shots folder).
- **Checks on this PC**: `tests/run_all.py` wants llvm-mingw and MSYS2 UCRT64 (`gcc`, `g++`) on PATH and its compile
  cache out of the real `%LOCALAPPDATA%`: in Git Bash `PATH="$PWD/tools/llvm-mingw/bin:/c/msys64/ucrt64/bin:$PATH"
  LOCALAPPDATA='D:\git\totk-sw2-recomp\work\localappdata' C:/Python314/python.exe -I -B tests/run_all.py --changed
  <base> --jobs 12`. Without `g++`/`gcc` many checks fail at their compile, not at their test. `test_parity_gates`
  fails here (its temporary folder is on C:, the checkout on D:); `sites`' `repository.rs` lacks `event.skip` in
  `tests/site_owners.txt`; the doctest steps of `cfg` and `api` fail with no output. All three are older than the
  merges. Rust: `python -I scripts/dev.py cargo -- test --release -p <crate> --lib --tests`.

## Findings

- **fix/pacing: TotK at 60 fps, interval 1** (runs p0-off, p1, p2 of its worktree, profile from the pristine test
  save, Continue `22:A,26:A,30:A`). Since 784bf158 TotK was shown at the interval it asks for, and it asked for 2:
  30 fps at the right speed. The cause was the host's pacing sleep, not the game.
  - TotK's frame (main `0x803b5370`, run once a loop by `0x80bee57c` through the vtable at `0x83ab38e8`, slot +0xe0
    `0x82c3dc98`) calls vtable +0xf0, +0x70, +0x120 (`0x803d57a8`: nvnWindowAcquireTexture at `0x803d586c`, window
    `[obj+0x168]+0x70`, sync `+0x78`), +0xe8, then takes its CPU time `+0x130 = GetSystemTick - [+0xf0]`
    (`0x803b5478`), then vtable +0x110 (`0x806cdfac`): nvnSyncWait on the acquire's sync (`0x806ce054`) and on the
    frame's GPU sync (`0x806ce088`), the GPU measure (+0x118, `0x82c3df24`: `+0x138` = ConvertToTick of
    nvnDeviceGetTimestampInNanoseconds (GOT `0x83ad3768`) of the frame's end report, minus `[+0xf0]`), and stamps the
    next frame's start `+0xf0` after those waits (`0x803b54b4`).
  - The present-interval controller (`0x82c3e114`, object at frame+0x250, made at `0x80c2c3b8`): minimum 1, maximum 2,
    biases 0.05, raise after 3 frames (+0x10 2), hold 6 (+0x14). Interval = trunc(max(+0x130, +0x138) * 60 / freq +
    0.05) + 1, so a frame of 15.83 ms or more counts as 2. It stores the interval (+0x40, frame+0x88), 60 / interval
    (+0x50, frame+0x2a0) and calls nvnWindowSetPresentInterval (GOT `0x83ad3978`) at `0x82c3e2a4`.
  - Longshot slept for the pacing inside nvnWindowAcquireTexture and handed back a signalled sync, so the 16.7 ms (33.3
    ms at interval 2) fell inside +0x130. Run p0-off (the old behaviour, `HOS_VI_ACQUIRE_SYNC=0`): "frame work 33.0-33.6
    ms ... interval 2", 30.0 fps. The fix (`host/nn_vi.c` `hos_vi_acquire_on_sync`, `host/nvn_native.c`): for TotK the
    acquire returns at once, its sync holds the time the texture is free (`SYNC_DISPLAY`), and nvnSyncWait on it sleeps
    until then, where the console's display wait is. A second acquire before the wait is paced at the acquire (logged
    once; never seen). Runs p1 and p2: "frame work 1.0-4.8 ms, GPU end -10 to -15 ms after the frame's start, interval 1
    (1 to 2), step 1/60 s, global ratio 0.500", 60.0 fps (299-301 of 300 presents in 15.5-17.8 ms) from the save's load
    to the end, with Link walking; p2 has no interval change at all, p1 (cold shaders) one 1 -> 2 -> 1 during boot.
    The GPU end is negative because the replay's counter timestamps run at 0.1 times the clock from the last present
    (`gpu/vk/vk_replay.cpp`, NOP_REPORT_COUNTER).
  - The vi log's 5 s lines add "vi: the game's controller: ..." for TotK (the frame object from x19 at the acquire,
    lr `0x803d5870`).
  - TotK Recomp's sets for these sites, on the Switch 2 build. `fps60` (lower the minimum) is not needed: the minimum
    is already 1; its clamp is `0x82c3e1a8 cmp w10, w8` / `0x82c3e1ac csel w10, w8, w9, lt`. `realtime`: the
    frame-step producer is `0x803783c0`, the multiply `0x80378468 fmul s8, s0, s1` with s0 = 60.0 / frame+0x2a0
    (`0x8037842c` ldr, `0x8037845c` fdiv) and s1 = 0.5 when frame+0x224 bit 0 is set, else 1.0 (`0x80378464` fcsel);
    the frame object there is `[[x0+0xa8]+0x20]`. The global ratio is stored at `0x82c3dcd8`-`0x82c3dd00`
    (60 / frame+0x2a0 * 0.5 to `0x83b8c438`); its readers go through GOT `0x83ad53a8` (`0x8080fc0c`, `0x828d0860`,
    `0x828d11fc`, `0x828d1298`, `0x828d1374`).
  - Checks: `run_all --changed main` 77 passed, 1 failed (`test_parity_gates`, older), 9 skipped; the pacing fixtures
    with both compilers. `test_continuous_fps_cap`, `test_frame_rate_cap_30` and `test_pacing_policy` failed on main
    since 784bf158 (no `hos_game_is_totk` in their fixtures) and pass again.

- **Merge and verification, 2026-12-03.** `fix/textures`, `fix/host`, `fix/gates` and `fix/audio` merged into `main`
  in that order (`git merge --no-ff`), each without a conflict (textures and gates both change `host/nvn_native.c`, in
  different functions). After each merge the builder (when Rust changed) and the game were rebuilt and run once: `mt1`
  (title right), `mh1` (Continue loads, `threads: 6 cores`, `tier 0`), `mg1` (title; the five held mods, scene not
  watched), `ma1` (opening: no stub line, the light limiter added and removed after 9 frames, voice biquads set, level
  -28 to -41 dBFS, 0 clipped). Fixed on the way: the switch table lacked `HOS_TOTK_NX_GOB` and `HOS_NVN_LOG_PACKAGED`
  (`tests/test_switch_table.py`); `test_video_input_limit` did not cut `ready_event_for`, which fix/host's SDK 20 event
  goes through; `test_fs_save_commit`'s stand-ins lacked `hos_program_id` (already failing before the merges). Checks:
  `run_all --changed eda24663` 327 passed, 1 failed (`test_parity_gates`, older), 20 skipped; `cargo test --release`
  of `build-driver`, `build-assets`, `site-table`, `api`, `game-core`, `longshot-game`, `sysmod-scene`, `sysmod-hdr`
  all pass. The verification runs (the final build, 662 HLE, 59 OS-facing imports stubbed):

  | Run | Profile, input | What it showed |
  |---|---|---|
  | `v-title`, 50 s | `profile-m1` | the title right at 1,200 presents (logo, banner, mural, menu; the green brush strokes smooth); 2,760 presents at 60 fps, no fatal, no stub line |
  | `v-open`, 110 s | `profile-nosave` (empty) | Zelda under the castle at 2,400, the first gameplay at 3,000 (Link on the stones, hearts, Move / Controls / Camera), right; 6,480 presents at 60 fps, up to 1,383 draws a frame, 106 programs, 0 failed |
  | `v-cont`, 100 s | `profile-totk` (pristine), `HOS_INPUT_SCRIPT=22:A,26:A,30:A`, `HOS_INPUT_FRAME_CLOCK=1` | "Load save data?" for Yamiyo Shrine at 1,800, the shrine drawn from 2,280 on (Link, shield, HUD), 4,290-4,333 draws and about 860 passes a frame, 60 fps to 5,880 presents; `threads: 6 cores`, `tier 0`; audio -40 dBFS, 0 clipped; no fatal, no stub line. The pristine save was put back after it |

- **fix/textures: TotK's textures are in the Switch 1 GOB** (merged; runs t1-t6, o1, g1-g3 of its worktree). TotK copies
  its Switch 1 files' texels into the textures' storage as they are, in the Tegra X1's GOB, and Longshot read every
  block-linear storage in the Switch 2 GOB (offset bits 5 and 6 exchanged). The fix: `nvn_texdesc` has a bit `nx_gob`
  (`gpu/render/rx_nvn.h`, in the swizzle field's spare bits, no size change), set at `nvnTextureInitialize` for every
  block-linear TotK texture (`host/totk_textures.c` `totk_texture_made`, gated on `hos_game_is_totk()`). The renderer
  puts it in the image's key (`gpu/vk/vk_texture.cpp` `texture_get`: the cache key's layout bit 8, the fast lookup's
  `tile_h` bit 7) and reads or writes such a storage in the Switch 1 GOB: the GPU unswizzle and the two ASTC passes
  (`native_tiling` 0), the CPU unswizzle (`unswizzle_upload`, `texture_tiles::unswizzle`, `texdecode::deswizzle` with
  `nx`) and the write-back swizzle (`texdecode::swizzle` with `nx`). Nothing is converted in guest memory.
  `HOS_TOTK_NX_GOB`: 0 none, 1 only textures made with a packaged layout, 2 every block-linear one (TotK's default).
  - What TotK passes: 459 textures on the title are made with `nvnTextureBuilderSetPackagedTextureLayout`, **none with
    packaged data** (the game writes the texels itself, before `nvnTextureInitialize` for most, after it for 41).
    Layout bytes `[log2 block height, 0, 0, 0, 7, 0, 1, 0]` (the BNTX's `textureLayout`, `textureLayout2` 0x10007),
    flags 0x4. Another 605 textures (the world's TexToGo, the title's mural among them) have no packaged layout; render
    targets are flags 0x8. Nothing in a description separates Switch 1 data, so the whole game runs in the Switch 1
    GOB: with only the packaged-layout ones (t3) the mural stayed blocky. Offline, all 1,536 BNTX textures of the
    upgrade pack's UI have the target `NX  ` and `textureLayout2` 0x10007 (Switch 1 tools); no Switch 2-native texture
    was found. TotK's sdk names an NvRm attribute `ForceTegraRawSwizzling`.
  - The green jagged lines over the title were the title's effect textures (RGBA16F, odd sizes, loaded by
    `EffectResLoadingThread`) read in the wrong GOB: a frame dump (t6, step 313) showed them enter with the effect
    draws. They are now smooth brush strokes; still a flat bright green (HDR values up to about 9.9).
  - Four NVN procs added (`host/nvn_native.c`): `nvnCommandBufferReportValue` (a 4-byte `NOP_CLEAR_BUF`),
    `nvnCommandBufferDownsample` (a linear `NOP_COPY_T2T` of level 0), `SetColorReductionEnable` and
    `SetColorReductionThresholds` (no-ops); TotK called none of them in any run (first calls are logged).
  - Checks: `test_texdecode_swizzle` adds 768 Switch 1 layouts; `test_texture_tile_upload` both GOBs.

- **fix/host: host calls TotK needs around a save, cores, movies** (merged; runs h1-h9 from the test save).
  - `host/nn_fs.c`: HLE `GetSaveDataSize`, `GetSaveDataSizeMax` (both 0x6760000 bytes, journal 0x2c000) and
    `ExtendSaveData` (raises the size told); as lifted SDK code they reach the file-system proxy and abort on its empty
    reply. **Not reached in any run** (Continue, a manual save, a new game): their only caller, main+0x207ed68
    (`0x8209ed68`), is slot 0x110 of the vtable at `0x8384a9b0`, a flow node registered by hash `0xe3ff6789` (outputs
    "Success", "Failed") that makes the "savc" cache storage, compares the save's size with its maximum and calls
    `ExtendSaveData` on a difference. Which flow runs it (a Switch 1 save's upgrade, the upgrade pack's first start,
    Zelda Notes) is not known; with equal sizes it takes its Success path.
  - `host/mkw_glue.c` `hos_game_cores`: 6 for TotK (main.npdm cores 0-5), so `GetThreadAvailableCoreMask` is 0x3f and
    Havok's `hkHardwareInfo` (main+0x11bff28) counts 6 workers. `host/nn_applet.c` `GetCurrentGraphicsScale`: tier 0
    for TotK (TotK maps 1 and 2 to a byte of its render settings, anything else to 0, main+0x2c1dd98). The 40 stalls of
    run h1 were its first start translating every shader (h2, warm cache: none).
  - `host/nn_video.c`: the SDK 20.5.22 `nn::codec` calls TotK's movie shim (subsdk0 `multimedia_compat_nx`) makes for
    VP9, VP8 and AV1 (`Initialize*Decoder` without an output mode, `Calculate*DecoderWorkBuffer`,
    `Get*DecoderSubmissionReadyEvent(SystemEventType**, decoder)`, `MakeDecodeImagePreference(..., CodecMode)`,
    `InitializeDecoderImagePool(..., CodecMode)`, `GetDecoderImagePoolNativeImageHandle`); an SDK 20 preference sizes
    a non-RGBA pool as NV12 (w*h*3/2), not 4 bytes a pixel (OoT's SDK 22 path unchanged). `build-driver/src/hle.rs`
    `KEEP_LIFTED`: `nn::movie::Initialize`, `IsInitialized`, `Finalize` run as the SDK's code (the stub allocated no
    TLS slot, and the SDK's MediaExtractor then used slot 0: the h6 crash about 25 s into a movie).
  - TotK's movies: main's player (`0x82c4470c`) makes a 0xaa00000-byte heap, a `movie::Extractor` and, per VP9 track,
    `movie::Decoder(3, format 4, mode 1)`, then Configure (`DecoderAdapterImpl<VideoDecoder, VideoFrame>`, subsdk0
    `0x83c5ba78`), which sizes its memory from `CalculateDecoderImagePoolBuffer` and allocates input buffers of w*h*3/2
    from the same heap (at 4 bytes a pixel they did not fit: result 17). A failed Configure deletes the decoder and main
    writes through the renderer it never made (the write to guest 0x198 of runs h3-h5). Pictures are read back with
    `ReadDecoderOutputImageNv12`. **Left**: after `StartVp9Decoder` nothing feeds the decoder (no
    `SubmitVp9DecoderInputBuffer`; the extractor thread did open the .webm), so the memory's loading screen stays. The
    client gets an input buffer only when the adapter's count at +0x528 is above 0
    (`DecoderAdapterImpl::AcquireInputBufferIndex`, `0x83c5c2c0`); the adapter thread adds one each time the holder at
    +0x330 fires, the holder made from `GetInputReadyEvent`, i.e. our submission-ready event (signalled at creation).
  - Tools the branch used (copied to `work\branch-tools\host-dis\`, not committed: they read
    `work\build\image\image.bin` and `image.json`): `dis.sh <addr> [bytes]` (a slice of the image disassembled with
    MSYS2's `llvm-objcopy` and `llvm-objdump`), `plt.py` (the symbol a PLT stub reaches), `modplt.py`, `callers.py`,
    `callers_mod.py`, `adrp_page.py`, `xref_global.py`.

- **fix/gates: Longshot's Ocarina of Time assumptions gated off for TotK** (merged; the rows are
  `notes-oot-assumptions.md`'s). B10: `site-table` `load` gives `None` as soon as the core has sites and none names
  the build, so no core site is searched by signature in an unnamed build. Mods: in a build the tables do not name, a
  native system mod is held when its manifest lists a site or its own `sites.toml` defines one (`api::loader`
  `native_not_here`): camera-centering, shadows, sprint-walk, voice-language and widescreen are held ("not available
  for your game version"), the other 29 start. H4: the shadow bucket's Auto is 384 in OoT alone. H5:
  `HOS_SCENE_RGBA16F` on by default in OoT alone, and the hdr mod's RGBA16F wish reaches the host only where
  `render.sceneFormat` is placed. H6: OoT's clock-read return address only in OoT's build. H9: `game_wide_picture` is
  0 where `wide.outSize` is not placed (TotK keeps its 16:9 picture whole on a wider screen, run gates-wide). Scene mod:
  OoT's world program watched in OoT's build alone. LensEyePass: only in OoT or an unknown build; the renderer learns
  the build from `MkwVkHost.game_build` (`MKWVK_API_VERSION` 89). B14, B15, B17: the texts, button prompts and pipeline
  lists are made for OoT's build alone (the TotK finish has no warning now). B16: the census reads no
  `.Nin_NX_NVN.` file.
  - The 707 failed programs of the shader preparation (23,941 programs from 27,984 stages, 48.7 s) are **not** Switch
    1 stages: the 1,608 Switch 1 archives hold no stage with code. Each failing stage was traced to its archive by a
    census per file with the renderer's `code_key`: all 275 the preparation names are in `.Nin_Ounce_NVN2.` archives
    (`Shader/material.Product.140.product` 74, `cave_quadmesh` 21, `tree` 11, `cave` 10, `cave_variations` 3 bfsha, and
    many `Effect/*.esetb.byml`: wooden boxes, rafts, wagons). Eden's `LowerToMaxwell` refuses them (next step 3).
  - Side effect: the gates build with shader preparation copied its program cache (`spirv.pack.programs-fbec5445a3fc26ae`,
    101 MB, and `spirv.zidx`) into the builder's shader store under the real `%LOCALAPPDATA%\Longshot\shaders`: a build
    with preparation from an agent's shell wants `LOCALAPPDATA` under `work\` too.

- **fix/audio: TotK's audio effects** (merged; runs base, fx1-fx3, save1, save2). The host stubbed 65 of TotK's
  `nn::audio` imports, all effect calls; now all are HLE functions (`host/nn_audio.c`, "the SDK's other effects" and
  "other effects") over the DSP of TotK Recomp's `runtime/audio_effects.c` (delay, standard reverb) and
  `runtime/audio_mixer.c` (light limiter, biquad, buffer mixer) in `host/audio_effects.c` (MIT, notices kept, a
  paragraph in `host/PROVENANCE.md`). Each effect keeps the wire parameters the Switch 2 SDK's setters write, read from
  TotK's own sdk module with `dev disasm` (details in `host/nn_audio.c`'s comments). `RequestUpdateAudioRenderer` hands
  them to the mixer, which runs each effect on its mix in the order they were added, among the I3DL2 reverbs and Aux.
  An effect call on an object without the host's handle keeps the old answers (a game that never calls `Add*` runs as
  before). Switches: `HOS_AUDIO_LEVEL=1` (every 5 s the mix's RMS, peak, clipped samples and each effect's frames),
  `HOS_AUDIO_NO_EFFECTS=1` (the new effects passed through). Test: `tests/test_audio_effects.py`.
  - In the game: at boot TotK adds a light limiter to its final mix (6 channels, threshold 0.708, gains 1, attack 0,
    release 2 ms, look-ahead 4 of at most 9 samples, mode 1); at the first present its audio framework's deferred detach
    (`0x80c0db40`, slot 0x50 of the vtable at `0x83a790f8`) disables and removes it, as it did with the stubs. The
    voice biquads (one-pole low passes) now filter the voices; before they were dropped. Opening: RMS -28 to -44 dBFS,
    peaks to -7 dBFS, 0 samples clipped; the world from the test save: RMS -36 to -45 dBFS.
  - The delay, standard reverb, biquad filter effect and buffer mixer were **not reached** in any run: TotK builds them
    from its sound data by name (an effect builder whose vtable is at `0x83ad6578`; presets with keys `DspDelay`,
    `DspBiquadFilter`, `EarlyMode`, ...; the toolkit's wrappers `0x829a21d4` buffer mixer, `0x829a25e8` delay,
    `0x829a2d34` reverb, `0x829a30c8` biquad, `0x829a31ec` limiter), and neither the opening nor the shrine attaches
    one. They are checked by the unit test only. `GetLightLimiterChannelStatistics` and the float
    `SetBiquadFilterParameter` are not TotK imports and not implemented. A dump (`HOS_AUDIO_DUMP`) must be in
    `work\user\logs\` (the sandbox).

- **Run `m2b`, 2026-12-03** (the host changes below, profile `profile-m1` with the opening's save, 120 s, stopped by the
  cap): 6,960 presents at 60 fps, no fatal; the title screen from about 1200 presents on, waiting for input, "ZELDA, Nintendo Switch 2 Edition" with Continue, New Game, Options, amiibo and ZELDA NOTES
  Setting; the logo, the mural and the menu's frame are scrambled in blocks (the texture layout, above). The log has
  `oe: SetGraphicsTargetFrameRate(60)`, `fs: the save data of application 01007ef00011e000 asked: none`, `ro:
  RegisterModuleInfo` / `ro: LoadModule: no module is loaded`, `porter: Environment::createInstance: Zelda Notes is
  off`; the imports still stubbed are the audio effects only (`SetDeviceOutputVolumeAutoTuneModeEnabled`,
  `SetVoiceBiquadFilterParameter` with `TBiquadFilterParameter<short>`, the LightLimiter family).
- **Host changes for TotK** (all reached in run `m2b`): `hos_game_is_oot()` and `hos_game_is_totk()` beside
  `hos_game_is_mkw()` (`host/hos_main.c`, whole build ids); `host/totk_porter.c`: `nn::ro` loads no module but
  succeeds (`GetBufferSize` 0x1000, `LoadModule` 0: TotK aborts on a failure), and the 29 `porter::global::*` imports
  answer as an offline console with no linked account (instance() returns a zeroed object of 0x200 bytes in guest
  memory, never NULL; Messaging's +0xc0 is -1, else main `0x81dab1a0` writes through a null pointer; not authenticated,
  no messages, the store fails); `nn::oe` `SetGraphicsTargetFrameRate` (told), `GetPreviousProgramIndex` -1,
  `TryPopLaunchParameter` none, `SetUserInactivityDetectionTimeExtendedUnsafe`; `account::PopOpenUsers` 0;
  `nifm` offline; `prepo` `AddInternetConnectionStatus`, `RequestImmediateTransmission`; `nfp::GetState`;
  `nn::fs` `IsSaveDataExisting` / `MountSaveDataReadOnly` answer no save for another application (the id compared
  without its top byte and low 12 bits). Before it, TotK's prequel check mounted its own save as Breath of the Wild's
  (`fs: mounted prsv: -> ...\save\5a3c...0001` in the M1 run).
- **Run `m2a`, 2026-12-03** (the jump-table fix alone, profile `profile-m1` with no save, 150 s, stopped by the cap):
  8,640 presents, 60 fps from the first 30 s on, no fatal. What the screenshots show: "The Legend of Zelda" (300
  presents) and "Tears of the Kingdom" (600) on black, then, with no save, the opening cutscene under Hyrule Castle (Link
  and Zelda on the stairs, Zelda's name card) and the first gameplay with the Move / Controls / Camera prompts and the
  hearts, Link standing (no input). Up to 1,400 draws, 160 passes a frame; 498 pipelines, 542 textures (1.4 GB); heap
  8,638 MB, as in M1.
- **Fix: the jump table at 0x8010d334** (`builder/crates/cfg/src/table.rs` `Bounds::end_block`, commit `0b153b3b`). The
  first diagnosis (in this page after M1) was wrong about which table: 0x8010d4c8 is case 10 of the table at `0x82eac88a` of the BR at
  `0x8010d334`, not of the hoisted-base table at `0x8010d114` (that one was found, its 29 targets right). The switch at
  `0x8010d320` (`adrp x9; add x9, #0x88a; adr x10; ldrh w11, [x9, x8, lsl #1]; add; br x10`) indexes with a byte
  loaded at `0x8010d2a0` and is reached by a B.NE from `0x8010d2ac`; no compare bounds it (the table has 11 entries,
  up to the next table at `0x82eac8a0`). The window's "general bound", kept across block ends, came from the earlier
  switch's `cmp w8, #7; b.hi` at `0x8010d2f8`, before a BR and a B: 8 entries read, cases 8 to 10 missing. The general
  bound is now forgotten at a B, RET or BR. Over TotK's image (`dev discover --tables`, before and after): 21 tables
  grow, 2 shrink (both over-reads: `0x83dec83c` 12 to its real 4, `0x801a003c` 1025 to 256 byte entries, its real
  bound 6 is a compare outside the window), none lost; test
  `a_compare_before_a_block_s_end_does_not_bound_the_table_after_it`. (`cargo test -p cfg`'s doctest step fails with
  no doctest output on this PC, before and after the change; the unit and discovery tests pass.)
- **M1 build, 2026-12-03** (Ryzen 9 9950X3D, 32 threads, 32 GB, NVMe; first build, nothing cached): read 0.4 s, lift
  2.8 s, compile 181 s (876 units, 31 jobs; compilers' time summed: host and game 2,946 s, renderer 460 s), the game's
  Rust 175 s (beside the compile), finish 1.5 s: **3 min 6 s** in all. `longshot-game.exe` 573 MB, `longshot_vk.dll`
  14 MB. The romfs index: 305,872 files, 18.1 GB, read in place from the .nup (19 s, beside the compile).
- **The image**: 4 modules (rtld at `0x80000000`, main at `0x80020000`, subsdk0 at `0x83C50000`, sdk at `0x83D90000`),
  77 MB, 742 hooks; 29 unresolved imports (main's imports of `libPorterDll`, the Zelda Notes module TotK loads with
  `nn::ro`, which the image does not hold). The host: 531 HLE functions, 22 NVN functions routed, 160 OS-facing imports
  stubbed; 15 HLE functions of the host have no import in TotK (newer `nn::codec` and `nn::audio` overloads).
- **The lift**: 277,036 functions, 13,762,377 instructions (the four modules), 3,227 jump tables, 386 units (5.6 GB of
  IR, the largest unit 34 MB); with `LONGSHOT_KEEP_IR=1` every unit was lifted in 8.6 s, 32 functions split into 150
  pieces, and **no instruction the lowering does not do** (no "lowering does not do" line): pointer authentication, LSE
  atomics and `ldapr` all lift. 6 functions edited, all the host's libc entry hooks (memcpy, memmove, memset, strlen,
  memcmp, strcmp); **no hook site placed** and the built-in mods' sites left out, as TotK's build is in no site table
  (`site_table::load` gives `None`: the core's required sites have no entry for 6fc84352 and no signature found).
- **Fix: the program, not the add-on** (`game-files/src/nup.rs` `Nup::pick_title`). TotK's .nup holds two titles of
  version 0: title 0 `0400F2C0115B6001` (exefs and the whole romfs, 196 KB of metadata with its name and icon) and title
  1 `0100F2C0115B7001` (no exefs, a romfs; its record's u32 at +0x18 is 2, the program's 0). `pick_title(None)` took the
  newest title, ties to the last, so the add-on: hence "no exefs/main". It now takes the newest title whose exefs holds
  a file (`Nup::is_program`); `Nup::add_ons` lists the romfs-only titles for the host's `MountAddOnContent` later. OoT's
  base plus update still picks the update.
- **Fix: two supported builds** (`game-files/src/checks.rs`): `SUPPORTED_BUILD` became `SUPPORTED_BUILDS = [TOTK_BUILD
  "6fc84352", OOT_BUILD "e0f3ccfa"]` with `is_supported`; `check`, `exefs_problem`, `check_supported_build` and the read
  stage (`build-driver/src/read.rs`) take either. `check --game <dump>.nup` now says "This is the version Longshot
  supports (build 6fc84352)."
- **OoT-only finish steps, harmless on TotK**: the texts step rewords 0 languages (TotK's `Mals/*.Product.142.sarc.zs`
  have none of OoT's strings); the button prompts are not made (no `Font2/Scalable/External.Nin_Ounce_NVN2.bfotf.zs`),
  a warning at the finish; the shader list reads TotK's archives (23,943 programs from 27,986 stages; one `rouleau`
  container "NDSR" skipped). Nothing was gated for M1; since fix/gates they are made for OoT's build alone.
- **The first run**, 2026-12-03, 47 s (AMD RX 9070 XT, driver 26.11.2): `_init_libc0`, `nnosInitialize`,
  `nninitStartup` (TotK's memory profile: program 81 MB, 10.3 GB available; host heap 8,638 MB), main's `DT_INIT`,
  subsdk0's, sdk's, `nnMain`; `fs: mounted content` (the romfs, read in place from the .nup); the NVN device (the native
  layer's 429 procs), a texture pool of 33,068 descriptors, a window of two 3840x2160 textures; the audio renderer
  opened; frames presented over the last 16 s or so (182 at 31 fps, then 59.7 fps, 780 in all), then the fatal jump
  above. Imports it called that the host lacks: `nn::ro::ProtectRelro`, `nn::oe::SetGraphicsTargetFrameRate`,
  `nn::oe::GetPreviousProgramIndex`, `nn::account::PopOpenUsers`.
