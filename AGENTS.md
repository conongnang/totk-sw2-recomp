# TotK Switch 2 Recomp: notes for agents

A static recompilation of *The Legend of Zelda: Tears of the Kingdom*, **Nintendo Switch 2 Edition** (program
`0400F2C0115B6001`, display version 1.4.3, main build id `6fc84352f8ff29908d3e708f11be183a9593c8e6`, with its upgrade
pack `0100F2C0115B7001`), into a native Windows x86-64 program with a Vulkan renderer.

It is a fork of [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) (a static recompilation of a Switch 2
game, lineage mkw-recomp → Hookshot → Longshot), taken at Longshot `b4d56f52`; the remote `longshot` points at the
local checkout `D:\git\Longshot`. Longshot's `host/` (Horizon OS for Switch 2) and `gpu/` (NVN 2 replayed on Vulkan,
SM86 shaders through Eden's recompiler) are the generic Switch 2; `builder/` lifts AArch64 to LLVM IR and compiles the
game; `game/` is the game side, written for Ocarina of Time (build `e0f3ccfa`). This fork makes TotK the game.

The Switch 1 port of TotK, [TotK Recomp](https://github.com/valentderah/totk-pc-recomp) at `D:\git\totk-pc-recomp`
(MIT), knows TotK itself: its host behaviour, memory and heap sizes, texture streaming, zstd, the frame-rate and
resolution patches. Its knowledge carries over; its code is NVN 1 / Maxwell.

## Rules

- **No game files, keys or anything made from them in git**: no ExeFS, RomFS, lifted code, images, shader dumps, frame
  dumps or screenshots of the game. Builds and work folders go under `work/` (ignored). `.gitignore` is the line;
  check `git status` before every commit.
- The dump: `<dump>.nup`, the developer's own dump of the game (its path on this project's PC is in `work\LOCAL.md`,
  which is not tracked), a NUP container: package 0 the base program `0400F2C0115B6001` with ExeFS and the whole RomFS,
  package 1 the upgrade pack `0100F2C0115B7001`, add-on content with a RomFS only. Never copy it; the game folder reads
  its RomFS in place.
- **Licence** ([NOTICE.md](NOTICE.md)): the repository as a whole is GPL-3.0-or-later ([LICENSE](LICENSE)), as Longshot
  and Eden's recompiler are. GPL-compatible code may be copied with its header and a row in the provenance files
  (`host/PROVENANCE.md`, `gpu/PROVENANCE.md`, `third_party/*/PROVENANCE.md`). TotK Recomp's MIT code may be copied with
  its copyright line kept and a row in NOTICE.md; its licence text is [LICENSE-MIT](LICENSE-MIT).
- Longshot's own process does not apply here: no forge, no team chat, no Test Farm, no pull requests to MagicBeanDev,
  and the job queue (`scripts/dev.py queue`) is optional. Commit to `main` of this repository in small commits with
  plain-sentence messages, each building. The repository is public (GitHub, remote `origin`, through the filtered
  branch `public`): only the maintainer pushes, after checking that nothing made from the game is in the commits. Never
  push from an agent.
- The PC has one GPU, which runs at most two games at once. Start runs with main's `scripts\totk_run.ps1` (`-Root
  <worktree>` from a worktree): its queue, shared by this checkout and all its worktrees, runs two at once, first come
  first served, pauses while the user plays, and `-Exclusive` takes the GPU alone for timing measurements. Build with
  `scripts\totk_build.ps1`, which takes one of two build slots (more builds at once run out of memory), and put any other
  heavy `cargo` in one with `scripts\totk_slot.ps1`. Never run the game in fullscreen (`totk_run.ps1` sees to it). Stop only a
  process you started, by PID. Keep the window in the background where the game allows it, and cap every run's time.
- Parallel lines of work each get a worktree (`scripts\totk_worktree.ps1 -Name <name>`: branch `fix/<name>` at
  `..\totk-sw2-wt\<name>`, with its own `work\` and copies of the profiles). A branch writes what it found and what is
  left in `docs/totk/branch-<name>.md`, not in progress.md; the merge into `main` folds that page into progress.md.
  **The merge also removes the worktree and its branch** (`git worktree remove --force`, `git branch -d`): each one's
  `work\` holds a whole game build (about 10 GB); 26 left behind filled 248 GB by 2026-12-04. Its `tools\`, `.tools\` and
  `toolchain\` are junctions into the shared `%LOCALAPPDATA%\longshot-dev\tools-store`: unlink them (`rmdir` without
  `/s`) before deleting what Windows' long paths leave, never delete through them.
- **Every TotK run uses a profile under `work\`, never the default user folder.** Without a profile (or `--user`)
  the game's saves go to `%APPDATA%\Longshot`, where the user's Ocarina of Time saves live under the same user id and
  file names (`option.sav`, `slot_NN\progress.sav`): a TotK run would overwrite them. Start the game as progress.md says
  (the builder's `game` command with `LONGSHOT_PROFILE` set to a folder under `work\`), never write under
  `%APPDATA%\Longshot` or the real `%LOCALAPPDATA%\Longshot`, and never put a `user` folder in the game folder (the
  builder moves one into `%APPDATA%\Longshot` at a start). (A backup of the OoT saves taken 2026-12-03:
  `%APPDATA%\Longshot-save-backup-2026-12-03`.)
- **The test save** is the user's current TotK save (from the Switch 1 port; the Switch 2 Edition reads the same
  save data), in the profile `work\profile-totk`: `LONGSHOT_PROFILE=D:\git\totk-sw2-recomp\work\profile-totk`. Its
  `saves\save\5a3c9e1f0b7d24680000000000000001\` holds `option.sav`, `slot_00`..`slot_05` (each `progress.sav`,
  `caption.sav`; the newest is `slot_01`, a manual save at Lookout Landing's Skyview Tower made 2026-12-04 for
  checking what is seen: Continue goes there; the save before it is `work\saves\totk-current-before-lookout-2026-12-04`),
  `album`, `picturebook`. A pristine copy is in
  `work\saves\totk-current\save\5a3c9e1f0b7d24680000000000000001\`: copy it back (and empty the profile's
  `saves\save-work\`) before a run that must start from the same state, and whenever a run may have written a broken
  save. Runs that need no save can keep using a throwaway profile. Saves are game data: never commit them.
- **The user's own play** is in the profile `work\profile-play` (`scripts\totk_play.cmd`, the user's command) and its
  backups `work\saves\profile-play-*`: never run the game with that profile, never copy over, change or delete it.
- Keep `docs/totk/progress.md` current: what works, what is ruled out, the next step. A fresh agent continues from it.

## Toolchain (set up)

- Rust 1.99.1 (rustup, with `x86_64-pc-windows-gnullvm`); tools.lock's tools linked into `tools/` and `toolchain/`
  (`python -I scripts/dev.py tools`). Python: `C:\Python314\python.exe` (no mise on this PC; run scripts with `python -I`).
- Build the builder (about 1.5 min, incremental after): `python -I scripts/dev.py cargo -- build --release -p
  longshot-builder`. The program: `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe`.
- Build the game: `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game <dump>.nup
  --out work\game --work work\build --root . --no-prepare-shaders --output text`
  (docs/dev/reference/build.md; the stages one at a time: `dev image`, `dev lift`, `dev compile`). Long builds run in the
  background with their output in a file under `work/`.

## Where things are

| What | Where |
|---|---|
| What the Switch 2 Edition is, what changed against 1.4.3, the effort plan | [docs/totk/findings.md](docs/totk/findings.md) |
| Longshot's coverage of what TotK needs (NVN 2 procs, imports, HLE), with lists | [docs/totk/longshot-coverage.md](docs/totk/longshot-coverage.md), `docs/totk/data/` |
| Status, milestones, what is next | [docs/totk/progress.md](docs/totk/progress.md) |
| How Longshot works | [docs/dev/reference/architecture.md](docs/dev/reference/architecture.md), [builder.md](docs/dev/reference/builder.md), [build.md](docs/dev/reference/build.md), [hooks.md](docs/dev/reference/hooks.md) |
| GitHub's issues: the forms, what reads them, what closes them | `.github/ISSUE_TEMPLATE/`, `scripts/issue_triage.py`, `.github/workflows/` (a changed form field: `tests/test_issue_forms.py`) |
| Running and debugging the game | [docs/dev/developing.md](docs/dev/developing.md), [profiling.md](docs/dev/reference/profiling.md) |
| TotK's own behaviour (Switch 1) | `D:\git\totk-pc-recomp\docs\` (architecture.md, maxwell.md, agents/symptoms.md, switch2-edition.md), `runtime/` |
| Other Switch 2 references | `D:\git\dkb-pc-recomp` (Donkey Kong Bananza on TotK Recomp's code with NVN 2; GPL), `D:\git\Longshot-engine` |

## Code

- Comments say what the code does and why. Game-specific code is gated on the game's build id, never on a guest
  address alone (`host/hos_main.c` `hos_game_is_*`).
- `host/` and `gpu/` stay generic where they can: TotK-specific code goes in new files or behind the build-id gate, so
  Longshot's fixes still merge.
- **TotK is the only game this fork supports** (the user's decision, 2026-12-04). Ocarina of Time need not keep
  working: don't build, run or check it, and don't spend work keeping its paths right. The gates above stay for
  Longshot's merges, not for OoT. The user's OoT saves in `%APPDATA%\Longshot` are still never touched.
- Longshot's reference pages describe its design and still apply to the parts this fork has not changed.
