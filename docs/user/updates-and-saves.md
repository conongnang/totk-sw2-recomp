# Updates and saves

## Updates

TotK NS2E does not look for updates by itself. New versions are on the project's
[releases](https://github.com/conongnang/totk-sw2-recomp/releases) page:

1. Download the newest `TotK-NS2E-Setup-<version>-windows-x64.exe`.
2. With the game closed, put it in the folder of your current version and delete the old setup file (started there,
   the program of any name plays that folder's game; the old one would build the old version again). Your `profile\`
   (saves, settings, mods) stays as it is.
3. Start it. It sees it is a new program and builds the game again for it (a few minutes), then plays.

A new version can also go in a folder of its own: copy your `profile\` folder into it first, or bring your saves over
with [Saves](saves.md).

The game is built again by itself when the program or your copy of the game changed, or when a mod with code asks for
it. The update's log is `logs\totk_ns2e_update.log` in the game folder (`builds\default\`).

## Saves

Where they are and how to bring a save from TotK Recomp, an emulator or a console: [Saves](saves.md).

## Your settings

The Insert menu's settings are kept in `profile\settings\settings.toml`: only what differs from the defaults. Delete
it (with the game closed) to go back to every default. A switch file of your own, `totk_ns2e_env.txt` in the profile
(an older version's `longshot_env.txt` is still read), sets the advanced switches of [Advanced setup](advanced.md).
