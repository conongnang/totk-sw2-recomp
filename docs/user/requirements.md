# System requirements

**Your game copy:** *The Legend of Zelda: Tears of the Kingdom*, Nintendo Switch 2 Edition, version 1.4.3: program
`0400F2C0115B6001`, build `6fc84352`, with its upgrade pack (`0100F2C0115B7001`), as one `.nup` file or the `romfs` and
`exefs` folders. Keep it where it is: the game reads its files from it. Other versions are not supported; the program
checks the copy you choose before it builds and names the version it wants. TotK NS2E's own version (such as
`v0.1.0`) has nothing to do with the game's.

| Component | Needed |
|---|---|
| **Operating system** | 64-bit Windows 10 or 11, or x86-64 Linux with glibc 2.35 or newer ([Linux](steam-deck-playbook.md)) |
| **Processor** | A 6-core CPU with AVX2 (the release is prebuilt for x86-64-v3: Intel Core 4th generation (Haswell) and newer, AMD Ryzen); more cores build faster |
| **Graphics card** | Vulkan 1.3 with **mesh shaders**: NVIDIA GeForce RTX 20 series or newer, AMD Radeon RX 6000 series or newer, Intel Arc. The game draws its foliage, grass and many effects with mesh shaders; without them the picture is broken, and the game says so at its start |
| **Video memory** | 8 GB; more for 4K |
| **System memory** | 16 GB, with a page file Windows manages; 32 GB recommended |
| **Storage** | About 30 GB free in the program's folder (the build and the shader cache), besides your game copy; an SSD |

**Drivers:** an up-to-date graphics driver with Vulkan 1.3.

**The game's movies** need Microsoft's free AV1 Video Extension (most PCs have it); without it the game offers to open
its Microsoft Store page.

**Download:** the release is one file that brings its own compiler and tools: there is nothing else to install.

**We do not host, store or distribute game files.** You need your own copy, and TotK NS2E builds the game from it on
your PC. Next: [getting started](getting-started.md).
