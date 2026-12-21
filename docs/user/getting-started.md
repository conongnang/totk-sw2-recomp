# Getting started

TotK NS2E is built on your PC, from your own copy of *The Legend of Zelda: Tears of the Kingdom*, Nintendo Switch 2
Edition. It takes three steps.

## 1. Your copy of the game

One `.nup` file of the Nintendo Switch 2 Edition, version 1.4.3 (program `0400F2C0115B6001`, build `6fc84352`), with
its upgrade pack in the same file. An unpacked dump (`exefs` and `romfs` folders) works too. The game reads its files
from it where it is for good: keep it there. Moved or deleted, the program asks for it again. Other versions are not
supported: the program says which version it wants. [System requirements](requirements.md) has the PC it needs.

## 2. The program

Download `TotK-NS2E-Setup-<version>-windows-x64.exe` from the project's
[releases](https://github.com/conongnang/totk-sw2-recomp/releases), with its `SHA256SUMS` if you want to check it
(`Get-FileHash <file>` in PowerShell gives the same SHA-256). Put it in a folder of its own, with about 30 GB free (not
under Program Files). The file is not signed, so Windows may ask before it runs it the first time.

## 3. The first start

Run it. It asks for your copy of the game ("Pick your game dump (.nup)"), then builds the game in its folder: it reads
the dump, translates the game's code and compiles it, then prepares the shaders for your graphics card. That takes a
few minutes on a fast PC (about 3 minutes of compiling on 32 threads, then the shaders), longer on fewer cores. The
game starts by itself when it is done.

What the folder holds afterwards:

| Folder | What |
|---|---|
| `builds\default\` | The game built from your copy (never share it: it is made from the game's files) |
| `profile\` | Your saves (`profile\saves\save\`), settings, mods |
| `builds\default\diagnostics\logs\` | `totk_ns2e_log.txt`, the last run's log, and the runs before it |

Later starts play at once: start the same program again (or a shortcut to it). It builds again only when the program
or your copy changed.

### Keeping everything in one folder

Build files and the shader cache are normally kept outside this folder (`%LOCALAPPDATA%\TotK NS2E\cache`). To move the
whole game around, put an empty file named `portable.txt` beside the program before you start it: they are then kept in
`cache\` and `data\` there, with `builds\` and `profile\`. Close the game, move the folder, and start the program
again; after a move it may rebuild a part, and another graphics card or driver prepares the shaders again. The `.nup`
is read where it is: move it too, and pick it again if it is asked for. In a folder that is already set up, the first
start with `portable.txt` builds and prepares again, into the new places.

## Playing

- **Insert** opens the menu: graphics, sound, controls, mods, and About (the version, the projects TotK NS2E is based
  on, and the third-party parts with their licences). [Settings](graphics-and-controls.md) has the rows.
- Keyboard and mouse work out of the box: the mouse turns the game's own camera. A controller's buttons go by their
  letters (A at the bottom, as on an Xbox pad); Nintendo's layout is a choice in Controls.
- Saving is the game's own: its autosaves and manual saves go into `profile\saves\save\`.

Bringing a save from TotK Recomp, an emulator or a console: [Saves](saves.md). Something wrong: [Help](common-issues.md).
