## What's new

This version is for slower PCs and the Steam Deck. I don't have those, so I tested on a fast PC held back to behave like one. Your numbers
will differ, and I would like to hear them.

- **The game no longer gets slower the longer you play** (issue 42): it kept sorting every texture it had used since the start. If you set "Dead target
  sweep" yourself as a workaround, set it back to Auto.
- **Steam Deck**: Render resolution now really lowers the work for the graphics chip, and Auto draws at 75%. Frames come more evenly, and Link no
  longer jumps back and forth when the frame rate drops (issue 41).
- **PCs with few processor cores**: less work for the processor in every frame. Draw distance has two new choices, 70% and 50%, for when that is not enough.
- **Integrated graphics**: Link no longer jumps back and forth on slow frames there either.
- **Graphics cards with 2 GB**: the sun's shadows stay in the card's memory, and textures that had to leave it come back.
- **DualSense**: a click anywhere on the touchpad can open the map (Controls > Touchpad opens the map, issue 40). With the trigger effects on, L2 pushes back while
  Link holds his shield up. On Linux the touchpad no longer moves the mouse in the game.
- **Flydigi Apex 6 on Linux** is read as an Xbox controller, as the system's own support for it stalls. It has no gyroscope there for now.
- **Linux**: steadier sound when the processor is busy.
- **Smaller fixes**: button guides in the right place on 16:10 and 4:3 screens, a quick save is finished when you close the game right after it, and black
  pixels with some ReShade presets in HDR.

**Not fixed yet**: the thin lines in caves and shrines on an RX 7900 XTX.

**On Linux** you need x86-64 with glibc 2.35 or newer (Ubuntu 22.04 and later) and a recent graphics driver; on AMD, Mesa 26.3 works and
Mesa 25.2.8 lost the graphics card. Download the `.AppImage` file, make it executable and start it. What to do when it does not start:
[Steam Deck and Linux](https://github.com/$repository/blob/$version/docs/user/steam-deck-playbook.md).

**If something is slower, looks wrong or crashes, please send me the log.**

To update, run the new Setup file on Windows, or start the new AppImage on Linux: it finds your game and updates it there. The game is
built again, which takes a few minutes, and your saves and settings stay.
