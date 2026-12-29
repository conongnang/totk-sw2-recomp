# A Linux release: the AppImage and RecompLauncher

The maintainer's plan of 2026-12-29: publish an AppImage and support RecompLauncher on Linux. The work moves to a Linux PC. This page is
what was read in the code on Windows; **nothing in it was run on Linux**.

## What is there

- **The game builds and starts on Linux** from source: `scripts/build_linux.sh <dump>.nup` (README, "Linux"). Issue 24's two files, which stopped
  every Linux build of v0.6.2, are fixed and checked by `tests/test_host_names_linux.py`, but not built on Linux yet.
- **The builder's pieces for Linux are pinned** in `tools.lock` (clang and lld, a sysroot with glibc 2.35, FFmpeg, SDL, Rust, glslang, shaderc).
- **RecompLauncher's manifest is ready for both systems**: `recomplauncher.json` names `TotK-NS2E` beside `TotK-NS2E.exe`, and the builder speaks its
  lines (`--output recomplauncher`). `longshot-packager release recomplauncher` puts a Linux program under that name in a zip.
- **Windows releases ship such a zip already**: `TotK-NS2E-<version>-windows-x64-recomplauncher.zip`.

## What is missing

1. **`scripts/release_github.py` makes Windows files alone.** `cmd_build` stops when it is not on Windows; `SETUP_NAME`, `RECOMPLAUNCHER_NAME`,
   `RECOMPLAUNCHER_PROGRAM`, `DEV_BUILDER`, `rust_version` and the made program's name are Windows'. `from-source` builds for the PC it runs on, so on
   Linux it should give the one self-contained `TotK-NS2E`.
2. **`.github/workflows/release.yml` has one job, on Windows.** A Linux job beside it, both before the draft is published, and one `SHA256SUMS` of both.
3. **No AppImage is made.** Longshot's was its C# launcher's, which this fork does not have.
4. **README.md, `docs/user/steam-deck-playbook.md` and the release notes** say there is no Linux download.

## The order to do it in

1. `scripts/build_linux.sh`, and play from it. This settles issue 24. Then `tests/run_all.py`: many checks that Windows skips run only here.
2. `release_github.py build` on Linux: the self-contained program. Check it on a PC without the repository.
3. RecompLauncher's zip from it (`TotK-NS2E-<version>-linux-x64-recomplauncher.zip`), added to RecompLauncher itself and built from there. The program
   must keep its executable bit (the packager writes 0755; `recomplauncher_zip` in the Python script has to as well).
4. The AppImage around the same program.
5. The workflow's Linux job, then a release.

## Traps for the AppImage

- **It must not build beside itself.** The builder finds its folder from its own path (`current_exe`: `build-core/src/portable.rs`, `home.rs`). In an
  AppImage that is `/tmp/.mount_*`, read only and another one at each start. Nothing reads `$APPIMAGE` for a folder yet. The game (some 30 GB)
  needs one the player chose, or one beside the AppImage.
- **The program put in the game's folder** (`home.rs` copies the running program there) should be the program itself, not the mount's `AppRun`, or
  shortcuts and updates break once the mount is gone.
- **The build cache** already leaves the mount's changing path out of its keys (`build-compile/src/key.rs`), and the game starts without the AppImage's
  variables (`build-driver/src/shaders.rs`).
- **The sandbox**: the builder confines the game with user namespaces (`build-core/src/private_folders.rs`), which some systems switch off or restrict.
- **The setup window on Linux** was not looked at here: whether it opens, and under Wayland too.
- **glibc**: the game is made against 2.35, so Ubuntu 22.04 and newer. FUSE may be missing for the AppImage; `--appimage-extract-and-run` is the way round.
- **Mesa**: 25.2.8 lost the GPU on an RX 9070 XT while the game started, 26.3.2 did not (README).

## Working on Linux

- Clone GitHub's `main` and commit there. It has no common base with the maintainer's Windows `main`, so the commits are brought back there afterwards.
- Not in git, to bring along by hand: the dump (`TOTK_DUMP`, or its path in `work/LOCAL.md`), saves and profiles under `work/`, and the reply drafts
  for the GitHub issues, `work/issue-replies.md`.
- Every run uses a profile under `work/` (AGENTS.md). The `scripts/totk_*.ps1` are Windows'.
- Open and waiting for their reporters: issues 21, 29, 30 and 31 ([progress.md](progress.md), "Now").
