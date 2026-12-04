# fix/release: a player's path from their dump to playing

What a player of TotK NS2E (the Switch 2 Edition port; the project's name since 2026-12-04) does today, what this branch
changed for it, what was checked, and what is left before a release others can use. Everything in the checks ran
with the per-user folders pointed into `work\` (`APPDATA=work\appdata`, `LOCALAPPDATA=work\localappdata`).

## The player's path today

The program players start is the builder itself, renamed `Longshot.exe`, in a folder of its own (a *version folder*,
docs/dev/reference/build.md "Play"). A release ships it self-contained (its tools and sources inside); fix/ci makes
the GitHub release (`TotK-NS2E-Setup-<v>-windows-x64.exe`).

1. **The dump.** One `.nup` of the Nintendo Switch 2 Edition, version 1.4.3 (program `0400F2C0115B6001`, main's build
   `6fc84352`), with its upgrade pack `0100F2C0115B7001` in the same file. The game reads the `.nup` where it is for
   good: keep it there (moved or deleted, the game asks for a build again). An unpacked dump (`exefs/`, `romfs/`)
   works too.
2. **Check it** (optional): `Longshot.exe check --game <file.nup>` answers `supported (build 6fc84352)`. Another build
   is refused with the version it wants; Ocarina of Time's dump is refused by name.
3. **Build.** Started with no arguments, the program finds no copy and shows its first-run picker ("Pick your game
   dump (.nup)", which names the version above); or from a shell:
   `Longshot.exe build --profile <folder>\profile --game <file.nup>` (add `--prepare-shaders off` to leave the shader
   preparation to the first start). The build reads the dump, lifts the code and compiles about 880 units: about
   3 minutes on this PC (32 threads; see Checks), longer on fewer cores. It writes the game folder
   `builds\default\` beside the program, with the game's own title and icon read from the dump
   ("... (Longshot)" as the window title, the icon from the `.nup`: neither is in git).
4. **Play.** `Longshot.exe` with no arguments (or a shortcut to it): the fast check (a few ms when nothing changed),
   a rebuild only when the program or the dump changed, then the game with the profile `profile\` beside the program.
5. **The first start** prepares the shaders when the build did not (`prepare_shaders: false` in `profile.json`, or
   `--prepare-shaders off`): 142 s on this PC (24,000 programs on 32 workers) with the window all but still, then the
   game (with no save, the opening). Later starts take seconds. With the preparation at the build (the default) the
   build is that much longer and the first start as quick as the next.
6. **Saves.** The profile's `saves\save\5a3c9e1f0b7d24680000000000000001\`: `option.sav`, `slot_00`..`slot_05`
   (`progress.sav`, `caption.sav`), `album`, `picturebook`. A start without a profile (a bare game folder) keeps them
   in `%APPDATA%\TotK NS2E` (Linux `$XDG_DATA_HOME/totk-ns2e`), never in Longshot's `%APPDATA%\Longshot`.
7. **Bringing a save over** (TotK Recomp, an emulator, a console): `scripts\totk_saves.py` (below).

RecompLauncher (`recomplauncher.json`) runs the same two steps: `build --game {input:game} --profile
"{config}/TotK NS2E" --output recomplauncher`, then `Longshot.exe --profile "{config}/TotK NS2E"`; its input check asks
for build `6fc84352`.

TotK Recomp's player, for comparison, runs `TotK-Setup.exe`: it takes an NSP/XCI (compressed too), builds, prepares
the shaders at install, offers DLSS/FSR downloads, and keeps saves in `profile\save\<uid>\` beside `totk.exe`. Our path
has the same shape (one program, one build, then play); the setup wizard is the builder's picker and the launcher.

## What this branch changed

- **TotK NS2E's own folders (the most important item).** Ocarina of Time and TotK write saves of the same names
  (`option.sav`, `slot_NN\progress.sav`) under the same user id. Before: a TotK start without a profile kept its saves
  in `%APPDATA%\Longshot`, mixed with the user's OoT saves, and a play's first start copied whatever save it found there
  into its new TotK profile as "earlier saves" (TotK would have loaded OoT's files). Now
  (`build_core::user_folder::PER_USER` = `TotK NS2E`, `PER_USER_UNIX` = `totk-ns2e`):
  - the user folder of a start without `--user`: `%APPDATA%\TotK NS2E` (Linux `$XDG_DATA_HOME/totk-ns2e`);
  - the play's earlier-saves search looks there (and in the version folder's old game folders), never in
    `%APPDATA%\Longshot`;
  - the builder's cache and shader store: `%LOCALAPPDATA%\TotK NS2E\cache\longshot-builder` (Linux
    `$XDG_CACHE_HOME/totk-ns2e/longshot-builder`); a populated Longshot cache is no longer taken over;
  - the renderer's old shader store default, the NFC tags, DLSS's runtime folder and the Windows sandbox's grant
    record: `%LOCALAPPDATA%\TotK NS2E\{shaders,nfc,ngx,sandbox}` (builder, `host/nn_nfp.c`, `gpu/vk/spirv_pack.h`,
    `gpu/vk/vk_dlss.cpp`, `vk_dlssg.cpp`, the sandboxes' grants);
  - the mod tools' user folder (`modtool`), and RecompLauncher's profile `{config}/TotK NS2E`.
  `LONGSHOT_PROFILE`, `--user`, `LONGSHOT_CACHE`, `LONGSHOT_SHADER_STORE`, `LONGSHOT_NFC_DIR` and `RX_VK_DLSS_DIR` still
  win, so the `work\` profiles and `scripts\totk_run.ps1` / `totk_play.ps1` are unchanged.
- **The supported version.** The builder takes TotK's build alone (`game_files::checks::SUPPORTED_BUILDS`): a builder
  that also built OoT would put OoT's saves into TotK's folder. The messages name "the Nintendo Switch 2 Edition,
  version 1.4.3 (program 0400F2C0115B6001, build 6fc84352), with its upgrade pack"; OoT's dump gets its own sentence.
  The first-run picker's text and RecompLauncher's input label say the same.
- **A builder started as a player starts it** from a checkout (copied out of `target\`): its tree is named without
  `\\?\`, by which clang found no header beside any renderer source (every `gpu/vk` unit failed). A release's builder
  unpacks its own tree and was not affected.
- **A cache folder with a space**: the game's Rust took its flags through RUSTFLAGS, split at every space, so a build
  in `%LOCALAPPDATA%\TotK NS2E` stopped at `longshot-rs`; they go whole in `CARGO_ENCODED_RUSTFLAGS`
  (`build-compile/src/rust.rs`).
- **Save import**: `scripts\totk_saves.py` (no launcher import action exists in this repository; Longshot's C# launcher
  and `scripts\longshot_saves.py` are OoT's).

## Bringing a save into the port

The Switch 2 Edition reads the Switch 1 game's save data, and TotK Recomp and the emulators keep the same files.

```text
python -I scripts\totk_saves.py list   --profile <folder>\profile
python -I scripts\totk_saves.py import --profile <folder>\profile --from <TotK Recomp folder | emulator data folder | save folder>
python -I scripts\totk_saves.py export --profile <folder>\profile --to <empty folder | the other program's save folder>
```

`--from` finds the save folder below what it is given: TotK Recomp's `profile\save\<uid>\` (give the folder with
`totk.exe`), Eden-style `nand\user\save\0000000000000000\<uid>\0100F2C0115B6000\`, or a folder with `option.sav` (a
console save unpacked by JKSV and the like). Two saves found: it lists them and stops. Import replaces the port's save
whole and first moves it to `<profile>\save-backups\import-<stamp>\`; it refuses while the game runs and while
`saves\save-work\` holds an unfinished write. By hand it is the same copy: the save folder's contents into
`<profile>\saves\save\5a3c9e1f0b7d24680000000000000001\` with the game closed. (The test save of `work\profile-totk`
came from TotK Recomp this way, and its slots load: progress.md, M4.)

## Checks

- Unit tests: `build-core` (user_folder, sandbox), `build-driver` (layout, earlier_saves, carry_saves, shaders),
  `game-files` (checks), `modtool` (state); `tests/test_recomplauncher_json.py`, `tests/test_totk_saves.py` (new).
- `Longshot.exe check` on the user's `.nup`: `supported (build 6fc84352)`.
- The player's build in `work\player\` (`Longshot.exe build --profile work\player\profile --game <nup>
  --prepare-shaders off`, the builder copied out of `target\` as `Longshot.exe`): it failed twice before this branch's
  fixes, then built.
  1. Every renderer unit failed (`'vk_internal.h' file not found`): the tree found above the program was named
     `\\?\D:\...` (fixed, above).
  2. With the cache in `%LOCALAPPDATA%\TotK NS2E`, the game's Rust stopped (`--remap-path-prefix must contain '='`):
     its flags went through RUSTFLAGS, split at the folder's space. They go whole in `CARGO_ENCODED_RUSTFLAGS` now. The
     C, C++ and lifted units had built from the folder with the space.
  3. Built: 2 min 15 s with the object store of the attempts before (a first build from nothing on this PC is about
     6-7 min with 8 jobs while other agents build; 3 min with 16 alone). The game folder `builds\default\` has
     `longshot-game.exe`, `longshot_vk.dll`, SDL, `data\`, `config\`; the cache is
     `work\localappdata\TotK NS2E\cache\longshot-builder\`.
- `profile.json` after the build: `{"v": 1, "name": "Default", "game": "<the .nup>", "prepare_shaders": false}`.
- The player's first start (run `release-1`: `Longshot.exe` with no arguments in `work\player\`, through the GPU queue,
  240 s): the fast check found the folder current and started the game with `profile\`. The first start prepared the
  shaders first: `prepared 23941 shader programs (44148 new, 0 failed) in 142.0 s` on 32 workers; the window presented
  at under 1 fps meanwhile (what it shows then is fix/prepare's to look at; a slower PC takes several minutes). Then,
  with no save, the opening played at 57-60 fps (Zelda's line in the tunnels drawn right at 3,600 presents; 3,927
  presents by 240 s). The next start skips the preparation (the shader store keeps it).
- The folders that start made: `work\appdata\TotK NS2E\` (the user folder: `cache`, `logs`, `modstore`, `nfc`,
  `recordings`, `screenshots`, empty `save`/`save-work`, `mouse_sens.txt`), `work\localappdata\TotK NS2E\` (`cache`,
  `nfc`, `sandbox`), the saves in `work\player\profile\saves\` (the opening's album pictures, written by the game).
  Nothing under `work\appdata\Longshot`; no earlier saves copied in. (`work\localappdata\Longshot` holds only
  `tests/run_all.py`'s compile cache and the first failed build's cache, from before the rename.)
- `tests/run_all.py --changed main`: 74 passed, 2 failed (the DLSS 5 runtime checks, which named the old ngx folder:
  fixed), 7 skipped.

## After the merge (for the other lines of work)

`scripts\totk_run.ps1` and `totk_build.ps1` set `LOCALAPPDATA=work\localappdata`, so the builder's cache and shader
store move from `work\localappdata\Longshot\` to `work\localappdata\TotK NS2E\`: the first build after the merge
compiles from nothing (about 3 minutes; `dev build --work work\build` keeps its work folder) and the first run prepares
the shaders again once (about 2.5 minutes). The old folders can be deleted then. The profiles (`--user work\user`,
`LONGSHOT_PROFILE`) are untouched. A player who ran an earlier build of this fork without a profile has its saves in
`%APPDATA%\Longshot`, mixed with OoT's if any: nothing moves them (no such player outside this PC).

## What is left for a release others can use

- **Naming** (decided: TotK NS2E): the broad rename branch. User-facing places that still say Longshot, seen here:
  - program names: `Longshot.exe` (the builder players start; `play::NAMES`), `longshot-game.exe`,
    `longshot-builder.exe`, `longshot-packager`; the release zip names (`longshot-builder-<v>-<platform>*.zip`);
  - the window: title suffix " (Longshot)" (`game_files::title::SUFFIX`), class `Longshot` and message box titles
    (`host/display.c`, `host/hos_main.c`, `mf_av1.c`, `nn_video.c`, `hos.h HOS_GAME_TITLE`), the SDL title on Linux;
  - the builder's windows (`builder/crates/ui/ui/windows.slint`: titles, texts), its message boxes
    (`build_core::message_box`, "Longshot: ..."), `play.rs TITLE`, the "Longshot is building the game" lines;
  - the crash dialog and reports (`builder/crates/crash`), the bug-report and issue links (to
    `git.magicbean.dev/MagicBeanDev/Longshot`: `crash/src/names.rs`, `build-driver/src/bug_report.rs`,
    `game_ops.rs LONGSHOT_PAGES`), the perf report's client name, the pipeline share's fields;
  - the sandbox's AppContainer name and description ("Longshot's game, confined"), the session bus's "Longshot Playing";
  - the in-game menu's About and credits (`game/mods/menu/src/about.tsx`, `credits.ts`);
  - RecompLauncher's exit-code texts, the doctor's and the builder's error texts ("Longshot supports ...",
    "Longshot's tools"), the saves-moved note;
  - file names a player sees: `longshot_build.json`, `longshot_title.txt`, `.longshot_icon.jpg`, `longshot_options.ini`,
    `logs\longshot_update.log`, the cache's `longshot-builder` folder;
  - environment switches `LONGSHOT_*` (developer-facing; keep or alias);
  - every page of `docs/user/` (OoT's screenshots, Longshot Launcher, Hookshot, the emulators' save paths), README.md,
    `website/`; the icon (`assets/longshot.png`; the public branch's teal "S2" logo replaces it).
- **Where reports go** (a decision): the crash dialog's Report posts to Longshot-api
  (`data-services.magicbean.dev/telemetry/crash`), the opt-in build statistics to `.../telemetry/build`, and the issue
  links open Longshot's tracker. A TotK NS2E release should point them at its own tracker or turn them off.
- **The launcher**: Longshot's C# launcher (not in this repository) knows OoT alone; its library folders
  (`%LOCALAPPDATA%\LongshotLauncher`, `%LOCALAPPDATA%\Longshot\data\profiles`, `play.rs launcher_library`) would share
  OoT's profiles if a TotK version were installed in it. Either no launcher (the setup exe and the builder's picker),
  RecompLauncher with `recomplauncher.json`, or a launcher of TotK NS2E's own.
- **Licence notices** (a decision): GPL-3.0-or-later for the whole; the third-party notices of what the release carries
  (`third_party/*/PROVENANCE.md`, TotK Recomp's MIT lines where code came from it, the vendors' SDK licences for DLSS,
  FSR, XeSS downloads) should ship beside the program.
- **Distribution** (a decision): where the release is downloaded, code signing (Windows flags an unsigned exe), and the
  wording that no game files are included.
- **docs for players**: a TotK NS2E getting-started page in place of `docs/user/getting-started.md`, from the path above.
- Save import inside the program (a menu entry or a builder command) rather than a Python script.
