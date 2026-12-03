# Notices

TotK Switch 2 Recomp is free software under the [GNU General Public License, version 3 or later](LICENSE)
(GPL-3.0-or-later). It combines code under several licences; every part keeps its own notice, and the GPL covers the
whole.

    TotK Switch 2 Recomp: Copyright (C) 2026 the TotK Switch 2 Recomp contributors
    Longshot:             Copyright (C) 2026 the Longshot contributors
    Hookshot:             Copyright (C) 2026 NotRexed and the Hookshot contributors
    TotK Recomp:          Copyright (c) 2026 Valiantsin Dzerakh (MIT, LICENSE-MIT)

## Where the code comes from

| Origin | Licence | What | Notice |
|---|---|---|---|
| [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) at `b4d56f52644993466a894bd75e60d69ed0f0bf73` (a continuation of Hookshot; its lineage is mkw-recomp and TOTKPort's a64-kit) | GPL-3.0-or-later | Everything this repository does not list otherwise: the builder (`builder/`), the host (`host/`), the renderer (`gpu/`), the game side (`game/`), the scripts and the docs under `docs/dev`, `docs/user`, `docs/modding` | [LICENSE](LICENSE); Longshot's README in [docs/upstream/longshot-README.md](docs/upstream/longshot-README.md); [host/NOTICE.TOTKPort.md](host/NOTICE.TOTKPort.md) |
| Third-party code Longshot carries (Eden and suyu's shader recompiler, Sirit, the Vulkan Memory Allocator, SDL, Opus, stb_truetype, zstd, shaderc with glslang and SPIRV-Tools, fonts, Kenney's input prompts and others) | each its own (GPL-compatible) | `third_party/`, `gpu/vk/eden`, `gpu/vk/sirit` and the folders the provenance files name | `host/PROVENANCE.md`, `gpu/PROVENANCE.md`, `third_party/*/PROVENANCE.md` and the licence texts beside each part |
| [TotK Recomp](https://github.com/valentderah/totk-pc-recomp), the Switch 1 port of the same game | MIT | Findings about the game carried into `docs/totk/findings.md`; code ported from it says so in its header and gets a row here | [LICENSE-MIT](LICENSE-MIT) |
| This project | GPL-3.0-or-later | The TotK port: `docs/totk/`, `host/totk_*.c`, the TotK changes throughout the tree (the git history says which) | [LICENSE](LICENSE) |

Files ported from TotK Recomp, with the file they come from:

| File here | From TotK Recomp |
|---|---|
| `docs/totk/findings.md` | `docs/switch2-edition.md` |

## What this repository does not contain

No game files and nothing made from them: no executables, RomFS files, lifted or decompiled code, images, shaders,
textures, sounds, movies, saves, keys or screenshots of the game. Everyone builds the game from their own legally
obtained copy, on their own PC, and what the build makes stays there. `.gitignore` keeps the build's folders (`work/`,
`build/`, `gen/`, `image/`) out of git. The documentation holds facts about the game's code and files (names, counts,
offsets, sizes) needed to make it run, and nothing of the game itself.

Longshot's Ocarina of Time test saves, the pipeline state lists recorded from players' runs of that game, the MagicBeanDev
and Longshot artwork, Longshot's website and launcher screenshots, and the one file in a Nintendo format among its mod
examples (an animation built from the example's own glTF) were left out of this repository when it was forked.

## Trademarks

This is an unofficial fan project, not affiliated with or endorsed by Nintendo, MagicBeanDev or the TotK Recomp
project. The Legend of Zelda, Tears of the Kingdom, Ocarina of Time and Nintendo Switch are trademarks of Nintendo.
Longshot is the name of MagicBeanDev's project; this fork keeps some of its internal names (`longshot-builder`,
`longshot-game`) so that its code still merges, and is not Longshot.
