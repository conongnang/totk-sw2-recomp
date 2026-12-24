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

1. Download **`$setup`** below and run it.
2. One window asks for everything: your `.nup`, the folder the game goes in (the game, your profile and your saves are all
   there), shortcuts, and an upscaler if you want one.
3. Press **Build the game**. It compiles the game for your PC, which takes several minutes, and shows how far it is. Nothing
   of your copy leaves your PC, and nothing is downloaded unless you tick an upscaler and accept its maker's licence.
4. Play from the shortcut, or from `TotK-NS2E.exe` in the game's folder. It builds again only when it must.

From a terminal, in that folder:

```powershell
$setup_ps check --game "D:\Dumps\your-dump.nup"
$setup_ps build --profile "$$PWD\profile" --game "D:\Dumps\your-dump.nup"
$setup_ps
```

(`check`: is this dump the supported one; `build`: build without playing; no arguments: play.)

## What's new

0.6.0 brings a new setup, the mouse in the game's own menus, and sharper upscaling and frame generation:

- **The setup** asks for everything in one window: the folder, shortcuts, everything kept in one folder, less of the PC used
  while it builds. It shows the build's log and the time left, and remembers your choices. It can bring a save from an emulator
  or TotK Recomp, repair, move and remove the game.
- **AMD FSR 4, NVIDIA DLSS and Intel XeSS** can be ticked in the setup, which downloads them from their makers once you accept
  the licence.
- **The first build is faster**: 5 minutes on our PC, where 0.5.2 took 7 and a half.
- **The mouse works in the game's own menus**: point, click and use the wheel on the title screen, the save lists, the
  inventory and its tabs, System and Options, and move the map.
- **Button pictures follow what you use**: keyboard and mouse, or a controller, at once and with no restart.
- **Upscalers and frame generation** know how Link and other things move, not only the camera, so they stay sharp in motion.
  The hearts and the map no longer smear in generated frames.
- **Grass distance** moves the grass now, up to 200 %, and **Draw distance** is a new row for the scenery.
- **Naming a horse** opens a text window for the keyboard, the mouse or a controller. Before, it was always "Horse".
- **Saves**: closing the window while the game saves no longer loses that save, and quick save and quick load lose nothing
  when another program holds a file.
- **The Insert menu** shows only what does something in this game.
- When Windows runs out of memory, or the graphics card stops, a message says so and what to do.

These were tried on Windows with an AMD card. Not tried: DLSS, XeSS and NVIDIA's frame generation, any other card, naming a
horse at a stable, a real controller, and Linux.

**Known issues**: the game closed once while a save was loading, in about 130 loads of 0.5.0, and one player saw Link's legs
vanish after putting on trousers. We could not make either happen again. If you see one, please send us the log or the crash
report. Beside the inventory, the tabs of other screens and the button prompts can't be clicked.

To update, run the new Setup file: it finds your game and updates it there. The game is built again, which takes a few
minutes. Your saves and settings stay.

The `recomplauncher.zip` below is for RecompLauncher (otherwise take the Setup file), and on Linux one script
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
