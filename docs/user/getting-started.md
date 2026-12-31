# Getting started

TotK NS2E is built on your PC, from your own copy of *The Legend of Zelda: Tears of the Kingdom*, Nintendo Switch 2
Edition. It takes three steps.

## 1. Your copy of the game

One `.nup` file of the Nintendo Switch 2 Edition, version 1.4.3 (program `0400F2C0115B6001`, build `6fc84352`), with
its upgrade pack in the same file. An unpacked dump (`exefs` and `romfs` folders) works too. The game reads its files
from it where it is for good: keep it there. Moved or deleted, the program asks for it again at the next start. Other versions are not
supported: the program says which version it wants. [System requirements](requirements.md) has the PC it needs.

## 2. The program

Download `TotK-NS2E-Setup-<version>-windows-x64.exe` from the project's
[releases](https://github.com/conongnang/totk-sw2-recomp/releases), with its `SHA256SUMS` if you want to check it
(`Get-FileHash <file>` in PowerShell gives the same SHA-256). The file is not signed, so Windows may ask before it runs
it the first time. On Linux download `TotK-NS2E-<version>-linux-x64.AppImage` instead and make it executable
([Linux](steam-deck-playbook.md)). Where you keep the downloaded file does not matter: the setup puts its own copy in the game's folder.

## 3. The first start

Run it. One window asks for everything:

- **Your copy of the game.** Browse to it, paste its path, or drop the file on the window. It is checked at once.
- **Where the game goes.** A folder of its own; the setup offers one, and says at once when a folder can't be used (no
  room, protected by Windows, holding other things) or is a poor choice (OneDrive, a stick, a network drive). About
  30 GB free is recommended.
- **Upscalers**, if you want one: NVIDIA DLSS, AMD FSR 4 or Intel XeSS. The one made for your graphics card is marked.
  Ticking one shows its maker's licence first; nothing is downloaded before you accept it. The game runs well without
  any, has AMD FSR 3 built in, and you can add one later.
- **Keep everything in this folder**, the shortcuts, whether the game starts by itself when it is ready, and **Leave part
  of the PC free while it builds**, for a build that takes longer and leaves you the PC meanwhile.
- **Bring a save**: once you press Build, the setup shows the saves it finds of the emulators on this PC, by slot and
  date, and takes one from another folder too ([Saves](saves.md)).

**This PC** says in the same window whether your PC has what the game needs. A missing need that stops the game stops the
build; a weak one is only said. The time a build takes is an estimate until you have built once.

Then **Build the game**: it reads the dump, translates the game's code and compiles it, then prepares the shaders for
your graphics card. That takes a few minutes on a fast PC (5 minutes in all on 32 threads, most of it the
shaders), longer on fewer cores. The bar covers all of it. **Details** shows the build's log. **Cancel** stops it; what
is compiled already is kept for the next time, and so are your choices. The taskbar button shows the progress too, and
flashes at the end when the window is behind others.

What the folder holds afterwards:

| Folder | What |
|---|---|
| `builds\default\` | The game built from your copy (never share it: it is made from the game's files) |
| `profile\` | Your saves (`profile\saves\save\`), settings, mods |
| `builds\default\diagnostics\logs\` | `totk_ns2e_log.txt`, the last run's log, and the runs before it |

Later starts play at once: start `TotK-NS2E.exe` in that folder, or a shortcut to it. It builds again only when the
program or your copy changed.

### Changing something later

`TotK NS2E Setup options.cmd` beside the program (or Shift held while the program starts) opens the setup options: another
copy of the game, upscalers added or taken out (a few minutes, not the whole build), shortcuts, the game's and the saves'
folders, the last build's log, **Repair** for a damaged game, and **Clear builder files** for room on the drive. Also:

- **Add a mod** puts a mod you downloaded, a `.zip` or a folder, into your profile: [mods](using-mods.md).
- **Bring a save** copies one from an emulator, TotK Recomp or a folder. The program it comes from keeps it as it is, and
  the save you had here goes to `profile\save-backups\`.
- **Move** takes the game to another folder or drive. It copies everything, checks each copy, and only then removes the
  old one; if something goes wrong before that, the old one is as it was. Your `.nup` stays where it is.
- **Remove** deletes the game, the builder's files and the shortcuts, after a list with sizes. Your saves, settings and
  mods stay unless you tick them too, and you are asked again for those. Files the setup did not make stay as well.
  The program can't delete itself while it runs: it names the file to delete by hand.

### Updating

Download the new version and run it from anywhere. It finds the game you set up and offers to update it there; your
saves, settings, mods and choices stay, **What's new** shows what changed, and your save is copied to
`profile\save-backups\` first (the last three such copies stay). A game kept whole in its folder (below) is not looked for: choose that folder
as the place where the game goes, or put the new program in it and start it there. Keep the game closed meanwhile.

### Keeping everything in one folder

Build files and the shader cache are normally kept outside this folder (`%LOCALAPPDATA%\TotK NS2E\cache`), and the
setup's own choices in `%APPDATA%\TotK NS2E`. To move the whole game around, tick **Keep everything in this folder** in
the setup (or put an empty file named `portable.txt` beside the program): they are then kept in `cache\` and `data\`
there, with `builds\` and `profile\`. Use **Move** in the setup options, or close the game, move the folder, and start the program again; after a move it may
rebuild a part, and another graphics card or driver prepares the shaders again. The `.nup` is read where it is: move it
too, and pick it again when it is asked for. Changed for a game that is already set up, it builds and prepares once
more, into the new places; your saves stay in `profile\`, and mods you fetched and upscalers' files go along. Unticked,
the builder's files in the game's `cache\` are removed.

## Playing

- **Insert** opens the menu: graphics, sound, controls, mods, and About (the version, the projects TotK NS2E is based
  on, and the third-party parts with their licences). [Settings](graphics-and-controls.md) has the rows.
- Keyboard and mouse work out of the box: the mouse turns the game's own camera. A controller's buttons go by their
  letters (A at the bottom, as on an Xbox pad); Nintendo's layout is a choice in Controls.
- Saving is the game's own: its autosaves and manual saves go into `profile\saves\save\`.

Bringing a save from TotK Recomp, an emulator or a console: [Saves](saves.md). Something wrong: [Help](common-issues.md).
