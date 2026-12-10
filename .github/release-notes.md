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

(Rewritten for each release.) In 0.4.0, most of what TotK Recomp (the Switch 1 port) fixed is now here too
([docs/totk/recomp-audit.md](https://github.com/$repository/blob/$commit/docs/totk/recomp-audit.md) lists every fix and
where it stands):

- **No shader or pipeline preparation at the first start.** The setup now prepares the pipelines into the driver
  cache the game really reads, so the first start goes straight to the title (1.2 s on the test PC instead of a
  rebuild), and a fresh pipeline list of 8,634 pipelines leaves about 40 to compile in a first walk instead of 1,700.
- **Fewer hitches**: GPU memory is set aside ahead of need on a thread of its own (frames over 22 ms after the world
  appears: 15-23 a run before, 0-1 now), and the game's zstd decompression runs natively (4x faster).
- **More crashes guarded**: a charged spear hit above 60 fps, and the renderer's command memory now counted as the
  console counts it (a heap crash near Zora's Domain on Switch 1), beside 0.3.0's Ultrahand and aiming guards.
- **The mouse turns every camera directly**: the horse, lock-on, shield surfing, wakeboard, climbing and dialogue
  cameras take the mouse in degrees as aiming does. A **free camera** is on the Debug tab (off by default).
- **Above 60 fps**: the Tenbez Shrine launchers keep their reach, and the camera goes back to its distance after
  aiming with the mouse.
- **Temporal anti-aliasing before the particles**: with an upscaler engine (AMD FSR 3.1) dust and particles no longer
  smear or vanish, a reactive mask keeps them sharp, and motion uses the depth before the transparents.
- **Rendering**: lines are drawn at the game's width, and depth the game reads as data is sampled as the console does.
- New options: **Steady detail** (Graphics > Detail: keep the level of detail under load) and **Fixed upscaler
  exposure** (Upscaler: for DLSS, FSR 4 and XeSS, against flashing in the Depths). Both off by default.

The setup prepares the game again after updating (a few minutes): the pipeline records' format changed.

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
