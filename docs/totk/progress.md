# Progress

The current state of the TotK Switch 2 port, newest first within each part. Update it with every milestone and every
finding a later agent needs.

## Milestones

| # | Milestone | State |
|---|---|---|
| M0 | Fork set up: Longshot `b4d56f52`, toolchain, the stock builder builds from source | done (2026-12-03) |
| M1 | The builder reads TotK's .nup, lays out its image, lifts, compiles and links a game folder | done (2026-12-03): a first build in 3 min 6 s |
| M2 | The game boots: leaves `nnMain`'s start, mounts the RomFS, reaches its first NVN calls | done (2026-12-03): with the jump-table fix it runs 150 s at 60 fps with no fatal (run `m2a`) |
| M3 | First frames presented: the boot logo / title screen drawn | done (2026-12-03): the boot texts, the title screen (Continue, New Game, Options, amiibo, ZELDA NOTES Setting) and, with no save, the opening cutscene and its first gameplay drawn; file textures scrambled in blocks (below) |
| M4 | Gameplay: a save loads and the world renders | |
| M5 | Playable: controller and keyboard input, audio, saves | |
| M6 | TotK features: unlocked frame rate and resolution, the PC's settings | |

## Now

- **Next step (M4): the texture layout.** Every texture TotK loads from its files (UI BNTX, TexToGo world textures)
  comes out as blocky noise in otherwise right colours: the title logo and mural, the HUD's hearts, the rocks and stairs
  of the opening; textures the GPU draws (Link, Zelda's face, fog, text) are right. This is the case
  `notes-renderer-plan.md` section 6 foresaw: TotK's data is in the Switch 1 GOB layout and Longshot unswizzles every
  block-linear texture with the Switch 2 GOB (`gpu/vk/texdecode/block_linear.cpp`, `texture_tiles.h`, the
  `native_tiling = 1` passes in `gpu/vk/vk_texture.cpp`). Follow its steps: log the 8 bytes of
  `nvnTextureBuilderSetPackagedTextureLayout` once per value, then option A (convert packaged data Switch 1 to Switch 2
  at `nvnTextureInitialize`) or B (a TotK-wide Switch 1 layout), gated on `hos_game_is_totk()`; the terrain's ASTC arrays
  (CPU-filled, no packaged data) tell which. Check with `-Shots` on the title (about 1200 presents into a run with a save)
  and the opening (2100-3000 presents with no save).
- Then: start from the test save (`-Profile profile-totk`, the pristine copy put back first: AGENTS.md) to see a save
  load and the world (M4); the audio effects the host stubs (LightLimiter, voice biquad: the sound is dry, see
  `notes-host-plan.md` section 10); the B16 census fix (Switch 1 `Nin_NX_NVN` shader stages translated as Ampere: the
  first start of M1 counted 707 failed programs of 44,889) before shaders are prepared at build; the OoT gates of
  `notes-oot-assumptions.md` (H4 shadow bucket, H5 scene format, H6 clock, H9 widescreen, the mods' `native_not_here`).
- Also seen on the title, not yet explained: bright green jagged lines over the mural (an effect drawn wrong, or the
  title's own light effect; compare with a Switch 1 TotK Recomp screenshot of its title). The research notes
  `notes-host-plan.md`, `notes-oot-assumptions.md` and `notes-renderer-plan.md` are in the tree but not committed yet.
- The game folder builds: `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game
  <dump>.nup --out work\game --work work\build --root . --no-prepare-shaders --output
  text` (3 min 6 s from nothing; after a host or builder change 13 s to 1 min 9 s: only changed units compile).
- **Run it with `scripts\totk_run.ps1`**: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts\totk_run.ps1
  -Name <run> -Seconds 120 [-Shots] [-ShotEvery 300] [-Profile profile-m1] [-Env @{HOS_NVN_STRICT='1'}]`. It refuses
  to start while a game runs, sets the profile, `--user work\user`, `LOCALAPPDATA=work\localappdata` and
  `HOS_WINDOW_NOACTIVATE=1`, writes the log to `work\run-<run>.err` and screenshots (`RX_VK_SHOTS`, game data: never
  commit) to `work\shots-<run>\`, and stops the builder by its PID after `-Seconds` (the game ends with it). The
  default profile `profile-m1` is a throwaway: since run `m2a` it holds the save of a new game's opening, so the title
  shows Continue.
- How to start the game from an agent's shell: `longshot-game.exe` alone refuses to start (it must be started by the
  builder, `host/hos_main.c` `started_by_builder`). Use a profile under `work\` (AGENTS.md) and the builder's `game`
  command: `LONGSHOT_PROFILE=D:\git\totk-sw2-recomp\work\profile-m1` (a folder with `profile.json` `{"v": 1, "name":
  "m1"}` and `saves\`; `work\profile-totk` holds the test save), `HOS_WINDOW_NOACTIVATE=1`, then
  `longshot-builder.exe game work\game\longshot-game.exe --user D:\git\totk-sw2-recomp\work\user`, its stderr to a file
  under `work\` (the game's log lines all go there; `diagnostics\logs\` stayed empty). Cap the run and stop the builder
  by its PID: the game is in the builder's kill-on-close job and ends with it.
- **Pass `--user` as well as the profile.** The profile takes only the saves and settings; the user folder (cache
  storage, logs, recordings, mods' stores) stays `%APPDATA%\Longshot` without `--user`. The first run had no `--user`:
  it made empty folders there (`cache`, `logs`, `modcache`, `modstore`, `nfc`, `recordings`, `screenshots`), an empty
  `longshot_mod_items.txt` and `cache\0\storage\CacheStorageInfo.dat` (24 bytes), all new at 18:47-18:48 on
  2026-12-03; `save\` and `save-work\` (OoT's saves) were not touched. They were left for the user to remove.
- From the Claude desktop app's shell, `%LOCALAPPDATA%` is the app package's redirected folder (MSIX), and the builder's
  sandbox stops the start: `sandbox: the game could not be confined, and it never starts unconfined:
  %USERPROFILE%\AppData\Local\NVIDIA\DXCache could not be granted to the AppContainer (error 1920)`. Setting
  `LOCALAPPDATA=D:\git\totk-sw2-recomp\work\localappdata` for the builder's process keeps the sandbox on (the game runs
  confined, in an AppContainer) and it starts; the builder's cache and shader store are then under that folder too. A
  player's normal shell has no such redirect.
- The 21 native system mods (`game/mods/*`, written for OoT: camera-centering, cheats, widescreen, skip-title and the
  others) start at TotK's first frame. TotK has no sites, so their hooks are not placed, but any that reads OoT guest
  addresses at run time should be gated on the build id before M2 is called done.

## Findings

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
  container "NDSR" skipped). Nothing was gated for M1.
- **The first run**, 2026-12-03, 47 s (AMD RX 9070 XT, driver 26.11.2): `_init_libc0`, `nnosInitialize`,
  `nninitStartup` (TotK's memory profile: program 81 MB, 10.3 GB available; host heap 8,638 MB), main's `DT_INIT`,
  subsdk0's, sdk's, `nnMain`; `fs: mounted content` (the romfs, read in place from the .nup); the NVN device (the native
  layer's 429 procs), a texture pool of 33,068 descriptors, a window of two 3840x2160 textures; the audio renderer
  opened; frames presented over the last 16 s or so (182 at 31 fps, then 59.7 fps, 780 in all), then the fatal jump
  above. Imports it called that the host lacks: `nn::ro::ProtectRelro`, `nn::oe::SetGraphicsTargetFrameRate`,
  `nn::oe::GetPreviousProgramIndex`, `nn::account::PopOpenUsers`.
