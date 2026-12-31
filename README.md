<p align="center">
  <img src="assets/longshot.png" alt="TotK NS2E" width="160">
</p>

# TotK NS2E

A static recompilation of *The Legend of Zelda: Tears of the Kingdom*, **Nintendo Switch 2 Edition**, into a native
Windows x86-64 program with a Vulkan renderer. The game's AArch64 code is translated ahead of time from your own dump
and compiled into a Windows program; the console's system software and its NVN 2 graphics API are reimplemented. No
emulation runs while the game plays.

> [!IMPORTANT]
> This repository contains **no game files, no keys and no executable of the game**, and it does not explain how to
> get them. You need your own copy of the game. Everything a build makes from it stays on your PC; never share it.

It is a fork of [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot), a static recompilation of a Switch 2
game, whose builder, Horizon OS host and NVN 2 renderer it reuses, with knowledge and code from
[TotK Recomp](https://github.com/valentderah/totk-pc-recomp), the port of the Switch 1 version of the same game.

## Status

Playable. What works, what is ruled out and what is next is in [docs/totk/progress.md](docs/totk/progress.md).

| | State |
|---|---|
| The builder reads the dump, lifts and compiles the game | done: about 1.5 minutes on a 32-thread PC, and about 3.5 more for the shaders once |
| The game boots: the title screen, the opening, its first gameplay | done |
| A save loads and the open world renders: the surface, the sky, the Depths, the maps | done; every shader program translates |
| Keyboard and mouse, audio, saving | done: the mouse turns the game's own camera one to one and points in the game's menus; the button pictures follow what you play with |
| The memory movies, with their sound | done |
| 60 fps and higher | done: the game runs at real speed at the frame rate cap (up to 240), with the fixes for higher frame rates (climbing, fades, trampolines, the equipment cooldown) |
| Ultrawide and other screen shapes, the output resolution, HDR10 | done: the HUD and menus laid out for the screen's shape |
| Sun shadows | done |
| The Blood Moon at every load | fixed |
| Mods | the game's RomFS mods (and HD texture packs), ExeFS patches for this build |
| Upscalers and frame generation | AMD FSR 3.1 in every build; FSR 4, NVIDIA DLSS and Intel XeSS with their makers' files, which the setup program downloads when you ask for them |
| Zelda Notes | not yet |

## For players

### Linux

Use the **AppImage**. There is nothing to install or compile yourself: it brings everything it needs and builds the game for you.

1. Download `TotK-NS2E-<version>-linux-x64.AppImage` from the
   [releases](https://github.com/conongnang/totk-sw2-recomp/releases).
2. Make it executable: right-click it, *Properties*, and allow it to run as a program (or `chmod +x TotK-NS2E-*.AppImage`).
3. Start it, choose your own dump of the game and a folder with some 30 GB free, and press **Build the game**.

To update, start the newer AppImage: it finds your game, and your saves and settings stay. You need an x86-64 PC and the same graphics
cards as on Windows (below), on AMD with a recent Mesa (26.3 plays). The Linux version is newer and less tried than Windows'. If it
does not start, look at [Steam Deck and Linux](docs/user/steam-deck-playbook.md) first; if that doesn't help, open an
[issue](https://github.com/conongnang/totk-sw2-recomp/issues) with the log.

> [!TIP]
> Just want to play? Please don't build this repository's source yourself. It takes longer, needs more tools and is easier to get
> wrong, and the game you end up with is the same. Don't run the Windows setup through Proton either: that has not been tested.

### Windows

1. Download `TotK-NS2E-Setup-<version>-windows-x64.exe` from this project's
   [releases](https://github.com/conongnang/totk-sw2-recomp/releases) (check it against the release's `SHA256SUMS`
   if you like).
2. Run it. It is not signed, so Windows SmartScreen may warn the first time (*More info*, *Run anyway*). One window asks
   for everything: your own dump of the game (one `.nup` file of the Nintendo Switch 2 Edition, version 1.4.3, with its
   upgrade pack), the folder the game goes in, with some 30 GB free, shortcuts, and an upscaler if you want one.
3. Press **Build the game**. It builds the game (a few minutes; longer on fewer cores), prepares the shaders once, and
   starts it. Later starts play at once.

To update, run the new setup file: it finds your game and updates it there, and your saves and settings stay.

You need Windows 10 or later, a GPU with Vulkan 1.3 and mesh shaders (NVIDIA GeForce RTX 20 or newer, AMD Radeon RX
6000 or newer, Intel Arc) and 16 GB of RAM. Saves and settings are kept in the `profile` folder in the game's folder; the
setup can bring a save from TotK Recomp or an emulator, and `scripts\totk_saves.py` does the same from a terminal, a
console's save too. More: [docs/user/](docs/user/getting-started.md).

[RecompLauncher](https://recomplauncher.com) can set the game up too, on both systems: each release has a
`-recomplauncher.zip` for it.

The Insert key opens the menu: graphics, controls, mods and About. After a crash a window offers Report, which saves a
report on your PC for an [issue](https://github.com/conongnang/totk-sw2-recomp/issues): nothing is ever sent anywhere.

## For developers

Windows 10 or later, a GPU with Vulkan 1.3, Rust 1.99.1 (rustup, with the `x86_64-pc-windows-gnullvm` target) and
Python 3. The build tools (llvm-mingw, the Vulkan headers, FFmpeg, SDL) come pinned from `tools.lock`.

```powershell
python -I scripts\dev.py tools
python -I scripts\dev.py cargo -- build --release -p longshot-builder
target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game <your dump>.nup --out work\game --work work\build --root . --output text
```

On Linux, the script and what it needs are in [docs/dev/setup.md](docs/dev/setup.md#linux). It is for working on the code; to play, use
the [AppImage](#linux).

The dump is a NUP container holding the Switch 2 Edition's program (`0400F2C0115B6001`) and its upgrade pack. How the
build works: [docs/dev/reference/build.md](docs/dev/reference/build.md) and
[builder.md](docs/dev/reference/builder.md); how this port differs from Longshot: [AGENTS.md](AGENTS.md) and
[docs/totk/](docs/totk/). The release is made by `scripts/release_github.py` and `.github/workflows/release.yml`. Many
internal names are still Longshot's (`longshot-builder`, `longshot-game.exe`, the `LONGSHOT_*` switches) so that
Longshot's fixes still merge: [docs/totk/branch-rename.md](docs/totk/branch-rename.md).

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). Parts from TotK Recomp keep their MIT notice ([LICENSE-MIT](LICENSE-MIT)).
Where every part comes from, and its licence: [NOTICE.md](NOTICE.md).

This is an unofficial fan project, not affiliated with or endorsed by Nintendo. The Legend of Zelda, Tears of the
Kingdom and Nintendo Switch are trademarks of Nintendo.

## Credits

- [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) by MagicBeanDev and its contributors, continuing
  [Hookshot](https://github.com/NotRexed/Hookshot) by NotRexed, with its lineage from mkw-recomp; its README is kept in
  [docs/upstream/longshot-README.md](docs/upstream/longshot-README.md).
- [TotK Recomp](https://github.com/valentderah/totk-pc-recomp) by Valiantsin Dzerakh and its contributors.
- [@azeem51](https://github.com/azeem51): the native Linux build script
  ([pull request 16](https://github.com/conongnang/totk-sw2-recomp/pull/16)).
- Eden and suyu's shader recompiler, and the other third-party parts listed in [NOTICE.md](NOTICE.md).
