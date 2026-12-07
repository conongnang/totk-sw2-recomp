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

(Rewritten for each release.) In 0.2.0:

- **Ultrahand grabs objects** (issue #5): the green hand found nothing to pick up, which blocked the first shrine. The
  shader translator lost half of each object's address in the game's object pick; it keeps it now.
- **The Purah Pad camera no longer crashes** when it opens (issue #4).
- **Much less stutter in play**: the setup now prepares each shader's pipeline parts ahead, and the release carries
  TotK's pipeline list, so a new area no longer freezes while the driver compiles (in a measured stretch: 54 frames
  over 50 ms down to 9, the worst 2.2 s down to 0.3 s). The setup's preparation takes about 4 minutes longer after an
  update and about 1 GB more disk.
- **The menu's language is kept**: a Game language or Menu language picked in the Insert (F1) menu is no longer lost at
  the next start (issue #2).
- **Simplified Chinese and Korean** menu text draws every letter (issue #3).
- **Longshot's latest work** (254 changes): a search in the Insert menu, the menus at your display's refresh rate,
  texture packs and game-file mods loaded while the game runs, more DualSense and Xbox rumble options, and many
  renderer and controller fixes. The controller layout now defaults to **Auto**: an Xbox, PlayStation or Steam pad
  gets A at the bottom, a Switch pad or the keyboard the Nintendo layout.

The first start after updating translates the game's shaders again (the translator changed), which takes a few minutes.

Known: the game's own anti-aliasing is missing at high resolutions (its dynamic resolution skips its FXAA); not fixed yet.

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
