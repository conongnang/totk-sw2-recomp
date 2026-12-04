# Saves

TotK NS2E keeps your saves in the profile beside the program:
`profile\saves\save\5a3c9e1f0b7d24680000000000000001\` holds `option.sav`, `slot_00` to `slot_05` (each with
`progress.sav` and `caption.sav`), `album` and `picturebook`. They are the game's own files: the Switch 2 Edition reads
the save data the Switch 1 game writes, and TotK Recomp and the emulators keep the same files. A start without a
profile keeps them in `%APPDATA%\TotK NS2E`.

## Bringing a save over

From TotK Recomp, an emulator or a console, with the game closed:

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

Copy the `profile\saves\save\` folder somewhere while the game is closed. The script needs Python 3
(`python.org`); it uses nothing else.
