# Saves

TotK NS2E keeps your saves in the profile beside the program:
`profile\saves\save\5a3c9e1f0b7d24680000000000000001\` holds `option.sav`, `slot_00` to `slot_05` (each with
`progress.sav` and `caption.sav`), `album` and `picturebook`. They are the game's own files: the Switch 2 Edition reads
the save data the Switch 1 game writes, and TotK Recomp and the emulators keep the same files. A start without a
profile keeps them in `%APPDATA%\TotK NS2E`.

## Bringing a save over

With the game closed, open the setup options (`TotK NS2E Setup options.cmd` beside the program) and press **Bring a
save**. It lists the saves of the emulators on this PC by slot and date, or takes a folder you choose: TotK Recomp's, an
emulator's data folder, or what a console's save manager wrote. The first setup offers the same. The program the save comes
from keeps it as it is, and the save you had here is moved to `profile\save-backups\import-<date>\` first.

From a terminal, with the source code, a script does the same:

```text
python -I scripts\totk_saves.py list   --profile <the program's folder>\profile
python -I scripts\totk_saves.py import --profile <the program's folder>\profile --from <the other program's folder or save folder>
```

`--from` finds the save folder below what it is given:

| From | Give it |
|---|---|
| TotK Recomp | its folder (where `totk.exe` is; its saves are in `profile\save\<user id>\`) |
| An emulator (Eden and its forks) | its data folder (`nand\user\save\0000000000000000\<user id>\0100F2C0115B6000\` is found below it) |
| A console | the folder a save manager (JKSV and the like) unpacked, with `option.sav` in it |

Import replaces the port's save whole and first moves it to `profile\save-backups\import-<date>\`. Two saves found: it
lists them and stops; name the one. By hand it is the same copy: the save folder's contents into the folder above,
with the game closed.

## Taking a save out

```text
python -I scripts\totk_saves.py export --profile <the program's folder>\profile --to <an empty folder, or the other program's save folder>
```

The other program's save is backed up first (`<folder>.backup-<date>`).

## Backups

Before a new version of TotK NS2E plays your saves for the first time, the setup copies them to
`profile\save-backups\update-<date>\`. It keeps the last three of these copies.

The game keeps your last three saves by itself. After each save, by you or by the game, it copies the whole save folder to
`profile\saves\modstore\save-backup\`, in a folder named after the date and time, for example `20261224-103000`. The newest
one is the save as it is now, the other two are the ones before it. Each holds all your slots, the album and the options.

- **To put one back**, close the game, press **Bring a save** in the setup options, then **Another folder...**, and choose
  the backup's folder. The save you have now is moved to `profile\save-backups\` first. From a terminal:

  ```text
  python -I scripts\totk_saves.py import --profile <the program's folder>\profile --from <the program's folder>\profile\saves\modstore\save-backup\<date and time>
  ```

  By hand: close the game, move everything in `profile\saves\save\5a3c9e1f0b7d24680000000000000001\` to a folder of your
  own, and copy the backup's contents there.
- **To keep one for good**, rename it (`20261224-103000 before the castle`) or copy it somewhere else. Only folders with
  the game's own names are deleted when newer ones come.
- With less than 256 MB free on the drive no backup is made, so that the room is there for the save itself.

A backup of your own is as easy: copy the `profile\saves\save\` folder somewhere while the game is closed. The backups
above are on the same drive as the save, so they do not help when the drive fails. The script needs Python 3
(`python.org`); it uses nothing else.
