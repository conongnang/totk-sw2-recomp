# fix/port-saves: three save fixes from upstream

Branch `fix/port-saves` (worktree `port-saves`), 2026-12-24. The game was not run on this branch.

| Item | Fault | Change | Checked by |
|---|---|---|---|
| T a5dacb9f, quick save during a quick load | Real here: F6 while the game read the quick save's files asked for an autosave, whose copy then replaced that folder. F7 again ended the redirect between two files of one load | `host/totk_quicksave.c`: both keys are dropped, with a log line, until the load's reads are over (`reads_busy`: 10 s after the last read). When no file was read within 10 s of the confirmation, the presses missed the load: the keys work again and a quick save ends the redirect first. Our journal and slot moves are unchanged | `tests/test_totk_quicksave_overlap.py` (the whole file, a made-up game); fails before at the autosave asked for |
| L 55335b66, a failed in-place save | Real here: with no work copy, a write that failed after the game cut the file left it empty | `host/nn_fs.c` (`SaveKept`): the file is copied to `save-work/<uid>.<file>.<n>.kept` before the first change, put back at the close after a failed write, the change refused when there is no room for the copy. Fitted to our mounts (`save_in_place` finds the save; upstream has mount modes) | `tests/test_save_safety_windows.py`, the four `in-place` cases; all four fail on the code before |
| T c5b16d34, e95813af, f0de1586, the last three saves | There were no backups | `host/save_backup.h` (new, included by `nn_fs.c`); `scripts/totk_saves.py`; `docs/user/saves.md` | the same test's eight `backup` cases; `tests/test_totk_saves.py` |

## The backups

- In `<saves>/modstore/save-backup/<YYYYMMDD-HHMMSS>/`: the confined game may write only `save`, `save-work` and `modstore`
  of the saves folder, and the game sees none of it. They move with the profile when a player takes it to a new version.
- Made after a Commit that wrote a slot (not for `option.sav` alone, which the game writes at every start), by a thread that
  copies the whole save folder. So the newest backup is the save as it is now and two older ones are behind it; TotK
  Recomp moves the replaced save instead and has three older ones.
- Local time, no milliseconds; more in one second, or after a clock that went back, are numbered `-001` on.
- `HOS_SAVE_BACKUPS=0` keeps none. There is no row for it in the menu.

What the checks found in the first version, and what was changed for it:

- Windows does not replace a file another handle has open, even one that shares delete. The copier now has a file of the
  save open only while it reads it; a Commit that comes meanwhile stops the copier at its next 64 KB. If the copier is stuck
  in that very read for more than about a second, the Commit fails as for any other program holding the file: its journal
  stays and the game's next Commit finishes it.
- After such a half-done Commit the copier took a save folder with files of two saves. None is made now until the Commit
  that finishes it, which asks for one.

## The three together

- A quick save while a backup is copied: its Commit stops the copy, which starts again after it; its own copy of the slot
  only reads the folder, as the backup does (`backup-during-saves`).
- In place: no backups for the rest of the run, as nothing says when a save is whole; one being copied when the folder goes in
  place is thrown away (`backup-then-in-place`).

## Not proven

- A full disk and a stuck program are made by the test (a write that fails, a read that waits), not by a real full volume.
- The Linux file layer's side (`hos_posix_save_file_id`) was not compiled: no Linux here.
- In the game: that the confined game may make the folder (the quick save's, beside it, works the same way), how long a copy
  of a real save takes, and the ten seconds after a real quick load.
