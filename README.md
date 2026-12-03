# TotK Switch 2 Recomp

A static recompilation of *The Legend of Zelda: Tears of the Kingdom*, **Nintendo Switch 2 Edition**, into a native
Windows x86-64 program with a Vulkan renderer. The game's AArch64 code is translated ahead of time from your own dump
and compiled into a Windows program; the console's system software and its NVN 2 graphics API are reimplemented. No
emulation runs while the game plays.

> [!IMPORTANT]
> This repository contains **no game files, no keys and no executable**, and it does not explain how to get them. You
> need your own copy of the game. Everything a build makes from it stays on your PC; never share it.

It is a fork of [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot), a static recompilation of a Switch 2
game, whose builder, Horizon OS host and NVN 2 renderer it reuses, with knowledge and code from
[TotK Recomp](https://github.com/valentderah/totk-pc-recomp), the port of the Switch 1 version of the same game.

## Status

Early and experimental: not playable yet. What works and what is next is in
[docs/totk/progress.md](docs/totk/progress.md).

| Milestone | State |
|---|---|
| The builder reads the dump, lifts and compiles the game | done |
| The game boots and mounts its files | done |
| The title screen and the opening are drawn, at 60 fps | done; textures loaded from the game files are drawn scrambled |
| A save loads and the world renders | in progress |
| Input, audio, saves: playable | in progress |
| The PC's settings: frame rate, resolution, upscalers | later |

## Building

Windows 10 or later, a GPU with Vulkan 1.3, Rust 1.99.1 (rustup, with the `x86_64-pc-windows-gnullvm` target) and
Python 3. The build tools (llvm-mingw, the Vulkan headers, FFmpeg, SDL) come pinned from `tools.lock`.

```powershell
python -I scripts\dev.py tools
python -I scripts\dev.py cargo -- build --release -p longshot-builder
target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game <your dump>.nup --out work\game --work work\build --root . --output text
```

The dump is a NUP container holding the Switch 2 Edition's program (`0400F2C0115B6001`) and its upgrade pack. How the
build works: [docs/dev/reference/build.md](docs/dev/reference/build.md) and
[builder.md](docs/dev/reference/builder.md); how this port differs from Longshot: [AGENTS.md](AGENTS.md) and
[docs/totk/](docs/totk/).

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
- Eden and suyu's shader recompiler, and the other third-party parts listed in [NOTICE.md](NOTICE.md).
