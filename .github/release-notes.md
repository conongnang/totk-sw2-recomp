## What's new

- **Faster with FSR in heavy places**: FSR made the processor do extra work for every object in view. On our PC (RX 9070 XT, 4K, FSR 3.1,
  high settings), looking over the edge at the opening jump goes from 77 to 90 fps. We measured FSR 3.1 only.
- **Moving things are tracked in busy scenes**: with more than 4,096 draws in view, FSR did not know how some objects moved. There is
  room for twice as many now.

**On Linux** you need x86-64 with glibc 2.35 or newer (Ubuntu 22.04 and later) and a recent graphics driver; on AMD, Mesa 26.3 works and
Mesa 25.2.8 lost the graphics card. Download `$appimage`, make it executable and start it. What to do when it does not start:
[Steam Deck and Linux](https://github.com/$repository/blob/$version/docs/user/steam-deck-playbook.md).

**If something is slower, looks wrong or crashes, please send us the log.**

To update, run the new Setup file on Windows, or start the new AppImage on Linux: it finds your game and updates it there. The game is
built again, which takes a few minutes, and your saves and settings stay.
