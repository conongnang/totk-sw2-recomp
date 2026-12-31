## What's new

**Happy New Year, everyone!** This is the last version of 2026. Thank you for playing, for your reports and logs, and for trying fixes with
me. Most of what is new here started as one of your reports or ideas. I wish you all a healthy and happy 2027, in Hyrule and outside it.

- **The camera recognises what you photograph**: on some PCs the Purah Pad's camera never named its subject, so nothing went into the
  Compendium.
- **Hero's Path mode shows your path**: the green line was missing on every graphics card. Your recorded path was never lost.
- **Mods made for the Switch 1 version**: the setup options have **Add a mod...**, which takes a `.zip` or a folder, Atmosphere's too. Fan
  translations work this way. Mods with code of their own do not. How to: [Using mods](https://github.com/$repository/blob/$version/docs/user/using-mods.md).
- **RenoDX's HDR look**: with HDR on Native, highlights are brighter and keep their colour. If you use Native already, you get it with this
  update; the game's own look is Graphics > HDR > HDR tone mapper > Vanilla. I tried it on one HDR TV, so tell me how it looks on yours.
- **Motion for controllers in Xbox mode**: Controls > Motion can take it from a DSU (Cemuhook) program or a phone app. It is off by default.
- **Flydigi Apex 6 and Apex 6 Pro on Windows**: their own gyroscope and rumble work, with "Allow third-party apps to take over mappings" on in Space
  Station. Update the controller's firmware first: with an old one, up and down are swapped with left and right.
- **DualSense triggers for the bow and the shield**: R2 gets heavier as you draw, L2 pushes back on a block. Turn it on under Controls. If your
  DualSense does not vibrate on its cable, set Vibration to Basic.
- **Linux**: the AppImage opens its window on X11 systems without libxkbcommon-x11 too.

**Not fixed yet**: the thin lines in caves and shrines on an RX 7900 XTX. I am still looking for the cause with the player who reported it.

**On Linux** you need x86-64 with glibc 2.35 or newer (Ubuntu 22.04 and later) and a recent graphics driver; on AMD, Mesa 26.3 works and
Mesa 25.2.8 lost the graphics card. Download the `.AppImage` file, make it executable and start it. What to do when it does not start:
[Steam Deck and Linux](https://github.com/$repository/blob/$version/docs/user/steam-deck-playbook.md).

**If something is slower, looks wrong or crashes, please send me the log.**

To update, run the new Setup file on Windows, or start the new AppImage on Linux: it finds your game and updates it there. The game is
built again, which takes a few minutes, and your saves and settings stay.
