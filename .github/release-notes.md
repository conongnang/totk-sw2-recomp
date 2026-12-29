## What's new

- **TotK NS2E runs on Linux**: download `$appimage`, make it executable and start it. The same window as on Windows asks for your
  game and a folder, then builds the game. RecompLauncher on Linux has a zip of its own.
- **Much faster in heavy places**: with many things in view the graphics card often waited for the processor. On our PC (RX 9070 XT,
  1440p, high settings) Great Sky Island goes from 124 to 174 fps, with fewer hitches. We could not try an NVIDIA card.
- **The log says why a Blood Moon came**, and the crash window's report names the crash.

**On Linux** you need x86-64 with glibc 2.35 or newer (Ubuntu 22.04 and later) and a recent graphics driver; on AMD, Mesa 26.3 works and
Mesa 25.2.8 lost the graphics card. It is new, tried on one PC with an RX 9070 XT, and not on a Steam Deck. More, and what to do when the
AppImage does not start: [Steam Deck and Linux](https://github.com/$repository/blob/$version/docs/user/steam-deck-playbook.md).

**If something is slower, looks wrong or crashes, please send us the log.**

To update on Windows, run the new Setup file: it finds your game and updates it there. The game is built again, which takes a few minutes,
and your saves and settings stay.
