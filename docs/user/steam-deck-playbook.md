# Steam Deck and Linux

TotK NS2E runs natively on x86-64 Linux. Don't use the Windows program through Proton: that has not been tested.

## What it needs

- A graphics card with Vulkan 1.3 and mesh shaders, as [on Windows](requirements.md). On AMD, a recent Mesa: 26.3 plays; with
  Mesa 25.2.8 (Ubuntu 24.04's) an RX 9070 XT lost the GPU while the game started.
- glibc 2.35 or newer: Ubuntu 22.04, Debian 12, Fedora 36 and what came after them.
- About 30 GB free for the game's folder, besides your copy of the game.

## The AppImage

1. Download `TotK-NS2E-<version>-linux-x64.AppImage` from the
   [releases](https://github.com/conongnang/totk-sw2-recomp/releases).
2. Make it executable: in its properties in the file manager, or `chmod +x TotK-NS2E-*.AppImage`.
3. Start it. One window asks for [your copy of the game](getting-started.md) and a folder, and builds the game there.

The setup puts its own copy of the program, `TotK-NS2E`, in the folder you chose, with your saves and settings beside it.
Start that one, the entry in the applications menu (tick its shortcut in the setup) or the AppImage again: all three play the
same game. To update, start the newer AppImage: it finds your game and updates it there.

**The setup options** (another copy of the game, upscalers, repair, moving or removing the game): `TotK-NS2E setup` in the
game's folder, or *Setup options* in the menu entry's right-click menu.

**It does not start**: some systems have no FUSE, which mounts an AppImage. Start it as
`./TotK-NS2E-<version>-linux-x64.AppImage --appimage-extract-and-run`. Once the game is set up, the program in its folder
needs no FUSE.

**Nothing opens with v0.7.1 or v0.7.0 on X11**: those need a library some systems lack. Install it (`libxkbcommon-x11-0` on Debian, Ubuntu,
Mint and openSUSE, `libxkbcommon-x11` on Fedora and Arch) or take a newer release, which brings it along.

**From a terminal, without a window**:

```sh
./TotK-NS2E-<version>-linux-x64.AppImage build --game <your dump>.nup --profile <a folder>/profile --builds-dir <a folder>/builds
./TotK-NS2E-<version>-linux-x64.AppImage play --profile <a folder>/profile --builds-dir <a folder>/builds
```

Give whole paths: the AppImage's own folder is read-only.

## RecompLauncher

[RecompLauncher](https://recomplauncher.com) sets the game up from `TotK-NS2E-<version>-linux-x64-recomplauncher.zip`, as it
does on Windows.

## Not there on Linux

- The mouse does not point in the game's own menus (it does in the Insert menu); use the keys or a controller.
- Intel XeSS. AMD FSR 4 needs a Vulkan library of your own (`amd_fidelityfx_upscaler_vk.so`, in the game's folder): AMD
  publishes none for Linux. FSR 3.1 is built in, and NVIDIA DLSS is offered as on Windows.

## Steam Deck

It has not been tried on a Steam Deck. In the game a Steam Deck's button pictures are a choice of the **Button prompts** row
([settings](graphics-and-controls.md#every-setting)).
