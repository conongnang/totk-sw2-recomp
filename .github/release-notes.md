<p align="center"><img src="https://raw.githubusercontent.com/$repository/$commit/assets/longshot.png" width="96" alt="TotK NS2E"></p>

# $project $version

A native Windows build of *The Legend of Zelda: Tears of the Kingdom*, **Nintendo Switch 2 Edition**, made on your own
PC from your own copy of the game. This is a fan project, not affiliated with or endorsed by Nintendo.

## You need your own copy of the game

**This release contains no game files**: no code, no assets, no keys, nothing made from the game. It is the program
that builds the game from a copy you dumped yourself. You need:

- your own, legally dumped *Tears of the Kingdom — Nintendo Switch 2 Edition*, as one `.nup` file: the base program
  `0400F2C0115B6001` (display version 1.4.3) **with its upgrade pack** `0100F2C0115B7001` in it;
- Windows 10 or 11, x86-64, and a GPU with Vulkan 1.3;
- several GB free for the build and its caches.

Never ask for, or share, game files or keys.

## How to install

1. Download **`$setup`** below.
2. Put it in a folder of its own (say `C:\Games\TotK NS2E`): the game it builds (`builds\`) and your profile and
   saves (`profile\`) go beside it.
3. Run it. The first time it asks for your `.nup`, then builds the game: it unpacks the build tools it carries, reads
   your copy and compiles the game for your PC, which takes several minutes. Nothing is downloaded, and nothing of your
   copy leaves your PC. Then the game starts.
4. Run it again to play: it checks the game is up to date and rebuilds only when it must.

From a terminal, in that folder:

```powershell
$setup_ps check --game "D:\Dumps\your-dump.nup"
$setup_ps build --profile "$$PWD\profile" --game "D:\Dumps\your-dump.nup"
$setup_ps
```

(`check`: is this dump the supported one; `build`: build without playing; no arguments: play.)

## What's new

(Rewritten for each release.) 0.4.1 is a small release about building and installing; the game itself plays as in 0.4.0:

- **Keep everything in one folder**: put an empty file named `portable.txt` beside the program and the build files and
  shader cache stay there too, so the whole folder can be moved
  ([how](https://github.com/$repository/blob/$commit/docs/user/getting-started.md#keeping-everything-in-one-folder)).
- **A build that stopped with Windows' error 4395** while clearing its work folder should now go on. The error could not
  be reproduced here: if you had it, please say in
  [issue 14](https://github.com/$repository/issues/14) whether this release builds for you.
- **RecompLauncher**: the `recomplauncher.zip` below is the same program packed for that launcher. If you don't use it,
  take the Setup file.
- **Linux, from source**: one script builds the game natively from your own dump, by
  [@azeem51](https://github.com/azeem51), thank you! There is no Linux file in this release; the
  [README](https://github.com/$repository/blob/$commit/README.md) says how. On AMD use a recent Mesa.

Only display version 1.4.3 of the game is supported; 1.5.0 is not.

The project is early and experimental: what works and what does not is in
[docs/totk/progress.md](https://github.com/$repository/blob/$commit/docs/totk/progress.md).

## About this release

- Built from commit [`$commit_short`](https://github.com/$repository/commit/$commit) by GitHub Actions
  ([the workflow](https://github.com/$repository/blob/$commit/.github/workflows/release.yml)).
- **Unsigned**: neither the program nor `SHA256SUMS` is signed. Windows SmartScreen may warn the first time it runs
  (*More info*, *Run anyway*). Check the download against `SHA256SUMS`:
  `Get-FileHash .\$setup -Algorithm SHA256`.
- Licence: GPL-3.0-or-later. The program carries its own sources (`host/`, `gpu/`, the third-party code it builds
  from) and the build tools; the full source is this repository at that commit.
- Based on [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot), a static recompiler for Switch 2 games.
