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

0.5.0 adds cheats and a clearer view, and fixes cutscenes that ran too fast:

- **Cheats**: a new Cheats tab in the Insert menu, with 46 rows that work at once and stay on for the next start. All are
  off at first. About a dozen were tried in the game, not every one. What a cheat gives you stays in your save, so keep a
  copy of a save you care about.
- **Cheat files**: a mod can bring an Atmosphere cheat file, also one made for version 1.4.3 on the first Switch.
- **Clear fog**, on the Graphics tab: three strengths that thin the haze over the land and in the sky.
- **Cutscenes at the right speed**: memories and the Blood Moon scene ran too fast above 30 fps, almost 5 times at 144.
- **The ground in the Depths** no longer turns black after playing on the surface.
- **Cut grass** flies off again when you swing at it.
- **A crash in the Depths** under Faron, which closed the game without a message, should be gone. We could not trigger it
  ourselves, so please tell us if it still happens.

These were checked on Windows and on Linux, each with an AMD card.

**Known issue**: the game closed once while a save was loading, in about 130 loads. We do not know the cause yet, or whether
it is new. If it happens to you, start the game again, and please send us the crash report.

The first start after the update builds the game again, which takes a few minutes. Your saves and settings stay.

An empty `portable.txt` beside the program
[keeps everything in one folder](https://github.com/$repository/blob/$commit/docs/user/getting-started.md#keeping-everything-in-one-folder),
the `recomplauncher.zip` below is for RecompLauncher (otherwise take the Setup file), and on Linux one script
[builds the game from source](https://github.com/$repository/blob/$commit/README.md).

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
