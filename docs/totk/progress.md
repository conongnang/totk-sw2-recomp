# Progress

The current state of the TotK Switch 2 port, newest first within each part. Update it with every milestone and every
finding a later agent needs.

## Milestones

| # | Milestone | State |
|---|---|---|
| M0 | Fork set up: Longshot `b4d56f52`, toolchain, the stock builder builds from source | done (2026-12-03) |
| M1 | The builder reads TotK's .nup, lays out its image, lifts, compiles and links a game folder | done (2026-12-03): a first build in 3 min 6 s |
| M2 | The game boots: leaves `nnMain`'s start, mounts the RomFS, reaches its first NVN calls | the first run's log shows all three (below); not yet checked further |
| M3 | First frames presented: the boot logo / title screen drawn | 780 frames presented at 60 fps in the first run, what they show not looked at |
| M4 | Gameplay: a save loads and the world renders | |
| M5 | Playable: controller and keyboard input, audio, saves | |
| M6 | TotK features: unlocked frame rate and resolution, the PC's settings | |

## Now

- The game folder builds: `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game
  <dump>.nup --out work\game --work work\build --root . --no-prepare-shaders --output
  text` (3 min 6 s from nothing; log `work\build-m1.log`).
- The first run (2026-12-03) stops after 47 s and 780 presented frames with `FATAL: indirect jump to an address with no
  function at 0x8010d4c8` on three `BaseProcExecutor` threads (lr `0x807471b8`). The cause is in the lift's jump-table
  recovery: function `0x8010d0a0` (749 instructions, in `lifted_80101f68.ll`) sets its table base once in the prologue
  (`adrp x22, 0x82eac000; add x22, x22, #0x7d0` at `0x8010d0c8`) and dispatches in a loop at `0x8010d104..0x8010d114`
  (`cmp w8, #0x1c; b.hi; adr x9, 0x8010d118; ldrh w10, [x22, x8, lsl #1]; add x9, x9, x10, lsl #2; br x9`). Its
  other twelve tables load their base right before their `br` and are found; this one, with the base hoisted out of the
  loop, is not, so its 29 targets (0x8010d4c8 among them) are no blocks. Next step (M2): make the jump-table finder in
  `builder/crates/cfg` follow the base register back to the dominating `adrp`/`add`, with a test, then run again.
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
