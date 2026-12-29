# fix/rename: Longshot to TotK NS2E, and the project's logo

The user named the project **TotK NS2E** (2026-12-04). This branch renames what a player sees, puts the project's own
logo in place of Longshot's, stops every upload to Longshot's servers and points the links at this project's GitHub,
and rewrites the README and the player's pages. Internal names stay Longshot's so upstream's fixes still merge. Written
2026-12-04.

## What a player sees now

| Where | Before | Now |
|---|---|---|
| The game window's title | `<game> (Longshot)` | `<game> (TotK NS2E)` (`game_files::title::SUFFIX`; the game folder's `longshot_title.txt` is written again at the next build) |
| The window class, the console title, the framed-fullscreen property, the windowless stop window | `Longshot`, `Longshot.FramedFullscreen`, `LongshotHeadlessStop`'s title | `TotK NS2E`, `TotKNS2E.FramedFullscreen` (`host/display.c`, `host/fullscreen_style.h`, `gpu/vk/vk_main.cpp`, `host/windows_stop.c`) |
| The game's message boxes | `Longshot`, `Longshot: graphics card`, `Longshot: out of memory`, "Longshot's movies need ...", "This is a part of Longshot ..." | `TotK NS2E ...` (`host/hos.h` `HOS_PROJECT_NAME`, `HOS_GAME_TITLE`; `hos_main.c`, `mf_av1.c`, `nn_video.c`, `mkw_glue.c`, `game_module.c`, `vk_main.cpp`); the builder shows a game's box as `TotK NS2E: ...` and turns an older game's `Longshot: ...` into it (`build_core::message_box`) |
| The builder's windows (Slint) | "Longshot" titles, MagicBean's blue and four brand stripes | "TotK NS2E" titles, the logo's teal for the primary buttons and the bar, one teal line across the top (`builder/crates/ui/ui/windows.slint`) |
| The builder's texts | "Longshot is building the game", "Longshot isn't set up yet", the doctor's checks, `longshot: ...` lines in a terminal | "TotK NS2E is ...", `totk-ns2e: ...` |
| The crash window | "Longshot closed unexpectedly", Report automatically posting to Longshot-api, the issue form on git.magicbean.dev | "TotK NS2E closed unexpectedly"; Report automatically is never offered (no address); Report manually saves the report in `diagnostics\bug-reports\pending\`, copies it, opens a new GitHub issue with the answers in its title and body, and says where it saved it |
| The build's error window | Send report (to `data-services.magicbean.dev/telemetry/build`) | Save report: `diagnostics\logs\build-report.json`, its folder opened, "Nothing was sent: attach it to an issue at ..." |
| The Insert menu | the banner's "Longshot", the version line `Longshot v...`, About: "Longshot is built with these" | the banner's "TotK NS2E", `TotK NS2E v...`, About: a **Based on** section (Longshot, GPL-3.0-or-later, and TotK Recomp, MIT, with their links) above the credits, "TotK NS2E is built with these"; the fallback lines ("TotK NS2E's menu is starting"); the start-up screen's word `TOTK NS2E` |
| The Insert menu's pipeline share and Bug report | Longshot's issue 14, its issue form | this project's issues page |
| The Mods tab's texts | "Longshot Builder", "Longshot.exe play --safe-start", "a mod of Longshot's own" | "TotK NS2E", `TotK-NS2E.exe`, "TotK NS2E's own" |
| Help texts of three settings (audio capture, CRT, DLSS 5) | "Longshot" | "TotK NS2E" |
| The program a player runs | `Longshot.exe` (Linux `Longshot`) | `TotK-NS2E.exe` (`TotK-NS2E`): `build_driver::play::NAMES`, `release::program_name`, from-source's version folder, the RecompLauncher zip, `recomplauncher.json`, `scripts/release_github.py`. `Longshot.exe`, `Longshot` and `Longshot.x86_64` still play (`play::OLD_NAMES`), so an older shortcut works |
| The log | `logs\longshot_log.txt`, `.1.txt` ... `.4.txt` | `totk_ns2e_log.txt` ... (`build_core::game_log`); the runs before under the old names are renamed at the next start, so nothing is lost |
| The switch file | `longshot_env.txt` | `totk_ns2e_env.txt` first, `longshot_env.txt` still read where the new one is missing (`build_core::game_env::FILES`) |
| The update's log | `logs\longshot_update.log` | `logs\totk_ns2e_update.log` |
| The sandbox | AppContainer `Longshot.Game`, "Longshot's game, confined" | `TotKNS2E.Game`, "TotK NS2E's game, confined" (`build_core::sandbox_windows::CONTAINER`; the game's manifest identity too) |
| Other names | the SDL app id `dev.magicbean.Longshot`, WinHTTP's and the broker's user agent, the session bus's "Longshot Playing", OpenXR's application name | `io.github.conongnang.TotKNS2E`, `TotK NS2E` |
| RecompLauncher | "TotK Switch 2 Recomp", `Longshot.exe`, "Longshot isn't built yet" | "TotK NS2E", `TotK-NS2E.exe`, "TotK NS2E isn't built yet" |
| The logo | Longshot's striped logo, MagicBean's art in `assets/branding/` | the public branch's teal "S2" on a dark rounded square in `assets/longshot.png`, `longshot-window.png`, `longshot.ico`, `longshot-window.ico`, `longshot-desktop.ico`; `assets/branding/` and Longshot's `website/` deleted, as the public history has them |
| `docs/user/` | Longshot's and Ocarina of Time's pages | TotK NS2E's own getting started, requirements, saves, updates, help, privacy and reporting pages; the other seven pages renamed, with a note that they come from Longshot |
| README | Longshot's, behind a fork note | TotK NS2E's, from the public README: status, players, developers, licence, credits; Longshot's README in `docs/upstream/longshot-README.md`; `NOTICE.md` and `LICENSE-MIT` added, with this session's TotK Recomp files |

## Reports, links and updates

- **No upload anywhere.** `assets/addresses.ini` names no crash or performance address (a key left empty turns its
  use off), `crash::build_report::ADDRESS` is empty (the build statistics are never posted, Send report became Save
  report), and `crash::names::stamp_address` refuses any address on `magicbean.dev`, so a game folder an older build
  stamped with Longshot's server sends nothing either.
- **Links**: `build_core::project::{ISSUES, NEW_ISSUE, RELEASES}` (`https://github.com/conongnang/totk-sw2-recomp/...`):
  the crash window, the Insert menu's Bug report and pipeline share, the builder's error texts, and the links the game
  may open (`game_ops::LONGSHOT_PAGES`, now this repository's pages).
- **Updates**: the builder never checked for updates on its own; `fetch` (the launcher's command that installs a
  release of Longshot's forge) now says that updates come from this project's GitHub releases and asks no server
  (`LONGSHOT_FETCH_FORGE=1` asks Longshot's forge all the same, for a developer). **Left for a TotK NS2E update
  channel**: a check of `api.github.com/repos/conongnang/totk-sw2-recomp/releases/latest` (opt-in, with what it sends
  said in `docs/user/privacy.md`), a download of the setup file with its `SHA256SUMS` checked, and signing (the release
  crate's `trust` keys are Longshot's: the forge and delta code would need this project's key and host).

## Kept, and why

- **Crate and program names inside the game folder**: `longshot-builder`, `longshot-packager`, `longshot-game`,
  `longshot-rs`; the game's `longshot-game.exe` and `longshot_vk.dll`. The builder, the sandbox's plan and grants, the
  crash records, the profiler, `scripts\totk_run.ps1` / `totk_play.ps1` / `totk_build.ps1` (process name
  `longshot-game`) and many tests name them; a player never starts them (started by hand, the game says to start
  `TotK-NS2E.exe`), and the window and taskbar show the game's own name and icon. Renaming them is churn against every
  upstream merge for nothing a player sees.
- **The files of the game folder**: `longshot_build.json`, `longshot_version.txt`, `longshot_title.txt`,
  `.longshot_icon.jpg`, the caches (`longshot_programs.bin`, `longshot_pipelines.bin` ...), `longshot_hero.png`: the
  builder's own, read by the builder, the game and the tests; nothing a player opens.
- **The environment switches** `LONGSHOT_*`, `HOS_*`, `RX_VK_*` (the user's scripts set `LONGSHOT_PROFILE`), the
  protocol and event names, the record formats (`Longshot crash record 1`, the crash and perf JSON's `client`), the
  driver-faults files' header lines, C and Rust identifiers.
- **The mod API**: the `longshot/...` modules, `LongshotError`, `mod.toml`'s schema texts, the loader's and the manifest
  checks' messages ("only Longshot's built-in mods may hold"), the built-in mods' `author = "Longshot"` (they are
  Longshot's), `docs/modding/` with its `Longshot.exe mod ...` lines (a modtool test checks them). Modders read these;
  they are Longshot's API.
- **The logo files keep their names** (`assets/longshot*.png`, `*.ico`): the builder, the release notes, the game's
  menu and start-up screen and the icon test read them by name.
- **Per-user folders** were moved by fix/release (`%APPDATA%\TotK NS2E`, `%LOCALAPPDATA%\TotK NS2E`); the builder's
  cache folder inside is still `longshot-builder`.
- **Longshot and TotK Recomp credited** in the About page, the README's credits and `NOTICE.md`.

## Checked

- Rust: `cargo test --release` of build-core, crash, game-files, build-driver, longshot-builder, build-assets, release,
  longshot-packager, ui and build-compile (`LONGSHOT_NO_CLANG=1` as on this PC) pass, with the tests updated for the
  new texts and names and new ones for the log's and the switch file's old names, the kept report and the issue link.
- The build: `scripts\totk_build.ps1 -Builder` (5 min, shaders prepared).
- Runs (main's `totk_run.ps1`, the test save): `rn-1` (2,837 frames to the title screen, no fatal): the window's title
  read from the process, `The Legend of Zelda: Tears of the Kingdom (TotK NS2E)`; the game confined in the new
  container (`sandbox: confined by the builder (an AppContainer ...)`, its folder
  `%LOCALAPPDATA%\Packages\totkns2e.game\AC`). `rn-3` (headless, `RX_VK_SHOT_MENU=1`, Insert at 21 s): the menu's
  banner shows the teal "S2" logo and "TotK NS2E". The menu script's tab keys did not reach the hosted page in that
  run, so the About page itself was not seen on screen; its code and strings are checked by the build (the menu mod
  compiles and starts) and the i18n check.
- `tests/run_all.py --changed main` (llvm-mingw and MSYS2 on PATH, `--jobs 10`): 355 passed, 17 failed, 25 skipped;
  the failures this branch's names caused (bug report, game start, menu size and i18n, driver cache, pipeline share,
  display start-up and low-memory fixtures, no-game-title's allow list) were fixed and pass alone. Left failing, none of
  them this branch's: `test_parity_gates`, `test_i18n_complete`, `test_no_game_title`, `test_lifter` (known on this
  PC); `test_doc_commands` (a version line in `branch-ci.md`, as in this branch's base); `test_frame_rate_cap_30`
  (`hos_fast_forward` undefined in its fixture since d1057208, cherry-picked from main); `test_program_cache_store_record`
  (no `windres` on PATH). `test_utf8_paths`, `test_stack_commit` and `test_run_all_junit` failed under load and pass
  alone.
- The builder's windows were not opened (they show only for a first run, an error or a crash).

## Left

- **Discord**: the discord mod's default text (`Longshot {version} ...`) and its application id are Longshot's
  (fix/quicksave works on Discord: left to it).
- Two settings' help texts name the Longshot Launcher (the NFC tags row, the interface theme's first hint), and the
  OoT turf row offers "Longshot": they need new wording and translations.
- The modders' messages that say `Longshot.exe mod ...` (`TotK-NS2E.exe mod ...` or `longshot-builder.exe mod ...`
  run it now), and `docs/modding/`.
- `docs/user/images/guide/` holds Longshot Launcher screenshots no page shows now (`tests/test_guide_screenshots.py`
  checks them: delete both together).
- `docs/dev/` and the older `docs/totk/branch-*.md` pages still say Longshot where they describe upstream or history;
  `AGENTS.md`'s title says "TotK Switch 2 Recomp".
- **Merging with fix/prepare2**: its preparation finds the confined game's AMD driver cache with
  `GetAppContainerFolderPath` on the container's SID, which it gets from `container_sid()`, built on the one constant
  `build_core::sandbox_windows::CONTAINER` (commit 75040935, `container_folder`). This branch changes the name only in
  that constant (and the game's manifest identity, `build-compile/src/generated/res.rs`, which nothing looks up), so
  after the merge the preparation fills `%LOCALAPPDATA%\Packages\totkns2e.game\AC\AMD\VkCache`, where the confined
  game reads. Its test's literal path (`Packages\longshot.game\AC`) is a fixture only. Check after the merge: a
  prepared build's first run compiles no pipeline again.
- The Windows sandbox's grants made for `Longshot.Game` stay on the folders they were given (an ACE for a SID nothing
  runs as); AMD's driver cache of the confined game moves to `%LOCALAPPDATA%\Packages\totkns2e.game\` and is made again
  once.
- The version line shows Longshot's version number between releases (`v3.2.0 dev`, from git's describe of Longshot's
  tags): a release built by `scripts/release_github.py` gets its own name; this fork's tags (`v0.x`) would fix the
  development builds' line.
- `.forgejo/` (Longshot's CI and issue forms) still points at git.magicbean.dev and is not used: GitHub's forms are in
  `.github/ISSUE_TEMPLATE/`.
