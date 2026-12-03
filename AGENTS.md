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
- The user's dump: `<dump>.nup` (a NUP container: package 0 the base program
  `0400F2C0115B6001` with ExeFS and the whole RomFS, package 1 the upgrade pack `0100F2C0115B7001`, add-on content with
  a RomFS only). Never copy it; the game folder reads its RomFS in place.
- **Licence**: this repository is GPL-3.0-or-later, as Longshot is. GPL-compatible code may be copied with its header and
  a row in the provenance files (`host/PROVENANCE.md`, `gpu/PROVENANCE.md`, `third_party/*/PROVENANCE.md`); TotK
  Recomp's MIT code may be copied with its copyright line kept.
- Longshot's own process does not apply here: no forge, no team chat, no Test Farm, no pull requests to MagicBeanDev,
  and the job queue (`scripts/dev.py queue`) is optional. Commit to `main` of this repository in small commits with
  plain-sentence messages, each building. Never push anywhere.
- One game run at a time on this PC (one GPU). Before starting the game, check that no `longshot*.exe`, `totk.exe` or
  `Longshot.exe` is running; stop only a process you started, by PID. Keep the window in the background where the game
  allows it, and cap every run's time.
- Keep `docs/totk/progress.md` current: what works, what is ruled out, the next step. A fresh agent continues from it.

## Toolchain (set up)

- Rust 1.99.1 (rustup, with `x86_64-pc-windows-gnullvm`); tools.lock's tools linked into `tools/` and `toolchain/`
  (`python -I scripts/dev.py tools`). Python: `C:\Python314\python.exe` (no mise on this PC; run scripts with `python -I`).
- Build the builder (about 1.5 min, incremental after): `python -I scripts/dev.py cargo -- build --release -p
  longshot-builder`. The program: `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe`.
- Build the game: `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game <dump>.nup --out work\game --work work\build --root . --no-prepare-shaders --output text`
  (docs/dev/reference/build.md; the stages one at a time: `dev image`, `dev lift`, `dev compile`). Long builds run in the
  background with their output in a file under `work/`.

## Where things are

| What | Where |
|---|---|
| What the Switch 2 Edition is, what changed against 1.4.3, the effort plan | [docs/totk/findings.md](docs/totk/findings.md) |
| Longshot's coverage of what TotK needs (NVN 2 procs, imports, HLE), with lists | [docs/totk/longshot-coverage.md](docs/totk/longshot-coverage.md), `docs/totk/data/` |
| Status, milestones, what is next | [docs/totk/progress.md](docs/totk/progress.md) |
| How Longshot works | [docs/dev/reference/architecture.md](docs/dev/reference/architecture.md), [builder.md](docs/dev/reference/builder.md), [build.md](docs/dev/reference/build.md), [hooks.md](docs/dev/reference/hooks.md) |
| Running and debugging the game | [docs/dev/developing.md](docs/dev/developing.md), [profiling.md](docs/dev/reference/profiling.md) |
| TotK's own behaviour (Switch 1) | `D:\git\totk-pc-recomp\docs\` (architecture.md, maxwell.md, agents/symptoms.md, switch2-edition.md), `runtime/` |
| Other Switch 2 references | `D:\git\dkb-pc-recomp` (Donkey Kong Bananza on TotK Recomp's code with NVN 2; GPL), `D:\git\Longshot-engine` |

## Code

- Comments say what the code does and why. Game-specific code is gated on the game's build id, never on a guest
  address alone (`host/hos_main.c` `hos_game_is_*`).
- `host/` and `gpu/` stay generic where they can: TotK-specific code goes in new files or behind the build-id gate, so
  Longshot's fixes still merge.
- Longshot's reference pages describe its design and still apply to the parts this fork has not changed.
