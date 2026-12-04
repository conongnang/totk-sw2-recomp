# Branch fix/ci: TotK NS2E's GitHub release and build check

What this branch added, how it was checked on this PC, what only GitHub can check, and what needs the repository's
owner. Written 2026-12-04. The release's reference is [releases.md, "This fork's GitHub
release"](../dev/reference/releases.md#this-forks-github-release).

## What it adds

- **`scripts/release_github.py`** (standard library only, Windows): `build --version <v>` makes the release's files,
  `notes` the notes, `name` the setup file's name, `rust` tools.lock's Rust version. The project's name (`PROJECT =
  "TotK NS2E"`) and the file's (`SETUP_NAME = "TotK-NS2E-Setup-{version}-windows-x64.exe"`) are there alone; the
  workflow asks the script for both. `build`:
  1. `git archive --format=tar.gz --prefix=totk-ns2e/` of the commit (`--ref`, default HEAD): what is committed only;
  2. a `longshot-builder` to start from (`--builder`, else `dev.py cargo -- build --release --locked -p
     longshot-builder`);
  3. that builder's `from-source --archive <it> --commit <it> --name <v>` (build.md, "A builder from source"), the
     path the Longshot Launcher takes for a pull request: tools.lock's Windows tools and Rust, the crates, the commit's
     own builder compiled with the dist profile, RenHDrum, the third-party objects, the game's Rust and the pack, which
     is appended and read back. Its cache is `<work>/cache` (`LONGSHOT_CACHE`) and it runs with `LOCALAPPDATA` set to
     `<work>/localappdata`;
  4. the version folder's `Longshot.exe` (made windowed by from-source; it still speaks in a terminal it is started
     from) copied as the setup file, and run for `--version`, which must name the version;
  5. `SHA256SUMS` of the output folder, `sha256sum`'s format.

  Left out from Longshot's release (Tooling's `release.py`, not in this repository): the signature by Longshot's key,
  the deltas and manifest, RecompLauncher's zip, the Linux file, the check of the number against the commits.
- **`.github/workflows/release.yml`**: on a pushed tag `v*`, or by hand with a version (which becomes the tag on that
  commit). `windows-latest`; actions/checkout, setup-python (3.12) and cache, GitHub's own, pinned by commit; no
  third-party action. Steps: the version checked (its name, and no release of it yet); rustup's tools.lock Rust with
  the gnullvm target as the default; the downloads cache; `dev.py tools`; `release_github.py build --work
  $RUNNER_TEMP/rel --out dist`; `release_github.py notes`; `gh release create --draft` with the setup file and
  `SHA256SUMS` (`--verify-tag` for a tag, `--target <sha>` by hand, `--prerelease` for a version with a `-`), then
  published. `GITHUB_TOKEN` with `contents: write` only. A dispatch's version reaches the steps in the environment,
  never pasted into a script line.
- **`.github/workflows/build.yml`**: on each push to `main` (and by hand): the same setup, `dev.py cargo -- build
  --release --locked -p longshot-builder` and its `--version`. Kept because it is cheap and reliable: no game, no
  secret, the same pinned and checked downloads as the release, about 3 minutes of compile on this PC (32 threads), so
  roughly 15 to 25 on a 4-core runner; `cancel-in-progress` keeps one per branch.
- **`.github/release-notes.md`**: the notes' template (`string.Template`: `$project`, `$version`, `$setup`,
  `$setup_ps`, `$commit`, `$commit_short`, `$repository`). It says the player needs their own legally dumped `.nup` of
  the Switch 2 Edition with its upgrade pack, that the release holds no game files, how to install (download, a folder
  of its own, run it, pick the `.nup`), that it is unsigned and how to check `SHA256SUMS`. The logo is the commit's
  `assets/longshot.png` on GitHub (in the public history, the teal "S2" icon).
- **Builder changes** (each with its test):
  - `build-driver/src/sources.rs`: a release's pack may carry no pipeline state list, as `public`'s sources.rs already
    allows (this fork's public history has no `assets/pipeline_states/`). Its test now checks such a tree is taken.
  - `longshot-builder`: `play::alone`: a release's program (one carrying a pack) started with **no arguments** by a
    name that is not `longshot-builder...` plays, so the setup file, double-clicked where it was downloaded, asks for
    the player's `.nup` (the builder's own picker), builds into `builds/` beside it, keeps its profile in `profile/` and
    starts the game; later starts play by the version-folder rule as before. Before, that start said its usage to no
    one (a windowed program). Test: `a_release_started_alone_by_a_name_of_its_own_plays`.
  - `Cargo.toml`: the workspace excludes `work/`, so a from-source run whose cache is under `work/` (the script's
    default) builds RenHDrum's copied crate as a package of its own. Without it, cargo stopped with "current package
    believes it's in a workspace when it's not".

## Checked on this PC

- **tools.lock's URLs**, without credentials: the Windows SDL archive downloaded from `git-cdn.magicbean.dev` (1,085,230
  bytes, its SHA-256 the line's); the llvm-mingw and shaderc archives there, Rust's cargo on `static.rust-lang.org`
  and glslang's zip on GitHub (redirected to `release-assets.githubusercontent.com`) answer 200. from-source then
  downloaded all of the Windows tools (193 MB) and crates.io's crates.
- **The script on main's tree** (`work/release`, `--builder` this worktree's release-profile build, 12 jobs): the
  setup file, 320,658,775 bytes, its `--version` `longshot-builder v0.0.0-ci.2 (source 7b1a9083a8c42022)`; PE
  subsystem 2 (windowed). Times: the commit's builder 109 s (252 s the first time, its crates new), RenHDrum 17 s, the
  third-party objects 25 s, the game's Rust 154 s, the pack 4 s. The cache came to 6.1 GB.
- **`check --game <dump>.nup`** from that file (in `work/try`, `LOCALAPPDATA` and
  `APPDATA` under it): "supported (build 6fc84352)", exit 0.
- **The filtered tree**: a clone of the branch under `work/filtered` with the filter's paths removed
  (`assets/pipeline_states/`, `website/`, `assets/branding/`, `assets/saves/`, `docs/user/images/guide/`, the
  puffed-cucco `.bfres`) and `public`'s icons, built by the same script (`work/release-filtered`, sharing the first
  run's cache): `TotK-NS2E-Setup-v0.0.0-ci.3-windows-x64.exe`, 318,793,446 bytes, `--version` `longshot-builder
  v0.0.0-ci.3 (source b596d9659c9a8f70)`; the commit's builder 89 s, the game's Rust 125 s.
- **A game build from the filtered tree's setup file**, as a player's (`work/try2`, the file alone in it,
  `LOCALAPPDATA` and `APPDATA` under it, no checkout): `build --profile <work/try2/profile> --game <the .nup>
  --prepare-shaders off --jobs 8`: the carried tools unpacked, 567 of 884 units compiled, `longshot-game.exe` and
  `longshot_vk.dll` linked, `builds/default` made, exit 0, 5 min 24 s. The game was not started.
- **The unit tests** of the changed code: `cargo test -p longshot-builder alone it_plays_by_its_name` (both pass) and
  build-driver's `the_tree_carries_the_pipeline_state_lists_and_its_version`.
- **The workflows**: actionlint (mise.toml's 1.7.12) could not be run here (running a downloaded program was refused
  in this session) and no YAML parser is installed, so they were read through by hand: the expressions, the `pwsh`
  exit codes (each native command's checked; the step's last one is its result), the outputs passed through `env:`.
  `release_github.py name`, `rust` and `notes` were run.

## Not checked without GitHub

- Any run of the workflows: the runner's disk and time (one release about 10 GB of work folder; expect roughly an hour
  or more on 4 cores, two builder compiles, the game's Rust and the objects), `rustup default` taking the toolchain,
  `dev.py tools` compiling build-tools for the runner's MSVC host (Visual Studio is on `windows-latest`), MAX_PATH in
  the work folder (kept short: `$RUNNER_TEMP/rel`), the cache's restore, and `gh release create` and `edit` with
  `GITHUB_TOKEN`.
- The release page's look: the logo's raw link, the Markdown.
- Whether `windows-latest`'s CPU has x86-64-v3 (else from-source makes no third-party objects and a player's first
  build compiles them: slower, not broken).

## What needs the owner

- **Repository settings**: *Settings* > *Actions* > *General*: Actions allowed (GitHub's own actions at least), and
  *Workflow permissions* letting the workflow's `permissions: contents: write` through (the default "read" setting
  caps the token otherwise). If tags are protected (rulesets), the token must be allowed to create a tag for a
  release made by hand.
- **No secrets**: only `GITHUB_TOKEN`.
- **The public filter** must keep `.github/` and `scripts/release_github.py` (it did not hold `.github/` before: the
  public history had none).
- The first release: push a tag `v0.1.0` on `public` (or run the workflow by hand), then check the page, the two
  files, and `Get-FileHash` against `SHA256SUMS`; play-test the downloaded file on a PC with the dump.

## What is left

- Signing (an Authenticode certificate, or a signed `SHA256SUMS`) if the project wants SmartScreen quieter.
- The rename branch: `PROJECT` and `SETUP_NAME` in `release_github.py`, and the builder's own names (`Longshot.exe`,
  `%LOCALAPPDATA%\Longshot`, the window titles), which this branch left as they are.
- `tests/test_ship_state_list.py` still expects `assets/pipeline_states/`, so it fails on the public tree.
