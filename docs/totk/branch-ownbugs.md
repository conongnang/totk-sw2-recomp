# fix/ownbugs: bugs in the code this fork wrote or changed

A reading of the fork's own code to its end (`host/totk_*.c`, `host/prompts_totk.c`, the save's code in `host/nn_fs.c` and
`host/save_backup.h`, `gpu/vk/totk_taa.h`, `gpu/vk/totk_picture.h` and their callers, the `totk.*` sites, the
`scripts/totk_*`), with the two known items of 2026-12-24. No run was made: each fix below has a test without the game
that fails before it, and what only a run can show is said.

In the order of what they would do to a player.

## Fixed

1. **A save the game was writing when the window closed was lost.** `hos_fs_wait_writes` waited only while a file was open
   for writing. TotK writes a slot's files one after the other, then asks for the Commit; a close between two of them, or
   before the Commit, went on to `hos_fs_hold_saves`, after which no Commit can start. The save before it stayed whole.
   Now a save's file counts from its write until a Commit goes through, while the last write is under a second old and for
   3 s at most, as before. `tests/test_save_safety_windows.py` `close-between-files`, `tests/test_close_waits_for_save.py`.
2. **After a quick load whose presses reached no load, any save loaded in the next two minutes was the quick save.** The
   redirect of the slot reads ended only at its two-minute limit when nothing had been read. A Load from the game's own
   list, or the retry after a death, then read the quick save's files whatever was chosen. Now it ends after the 10 s in
   which a load's reads begin (in the one logged run of a quick load, under about 5 s). `tests/test_totk_quicksave_overlap.py`.
3. **The game had no save when another program held a file of the last run's work copy at the start.** `save_mount` removes
   `save-work/<user>` and refused the mount at the first file it could not delete. Tried for a second now, as the Commit's
   moves are. Case `mount-work-held`.
4. **A quick save could be lost or given up over a file held for a moment.** The two renames of the quick save's folder were
   tried once. And a game ended between them leaves the quick save as `slot.old`, which the next quick save deleted before
   its own copy was whole: with that copy failing too, there was none. `tests/test_totk_quicksave_overlap.py`.
5. **A quick save was given up although the game had saved**, when the autosave's Commit failed after its journal was in
   place (another program reading one of the slot's files) and the game's next Commit ended it: that one had nothing left of
   its own to do and did not count as a slot written. Case `backup-during-saves`.
6. **A failed save said nothing, not even in the log.** TotK asks for the Commit again at once and without end while it
   fails (its save thread loops on the result), so a full disk shows as a saving mark that never goes. The log now has
   Windows' error, for the first eight in a row and every 256th, and the save that goes through after them.
   Case `commit-failed-then-through`.
7. **A quick save the game held back for 5 s wrote into memory that may no longer be the AutoSaveMgr's.** It cleared bit 0 of
   the request byte at the address it had noted; a load or the title screen in between ends that manager. The manager is
   found again now, and must be the one that took the request.
8. **The same timeout left the game's wait before its next autosave at 0**, so the game autosaved on its own as soon as it
   could, over the oldest autosave. The wait goes back with the request. Both in `tests/test_totk_quicksave_overlap.py`.
9. **A damaged JPEG stopped the game** (Longshot's `bf29289c7`). A jump, not a call, to a function that calls `setjmp` took
   no host setjmp, so the `longjmp` found no place to come back to. TotK's image has five such jumps, all in the SDK:
   `nn::image::JpegDecoder::Decode` (called from the game's code), `DecodeWithPreconfiguredDecoder` and libpng's three
   `png_image_begin_read_from_*`. Ported without the part for import slots read at run time, which this fork has not. As it stands
   there it left TotK's two `JpegDecoder` jumps as they were: the function they jump to ends in a call of
   `__stack_chk_fail`, right before one of the two, and the rule for loops took that for a way round. A call that ends a
   function is taken not to return now; all five have the host setjmp in the built game's objects.
   Test `an_owners_own_jump_to_its_start_takes_no_second_setjmp` in `builder/crates/lift`. It checks the lifted code;
   Longshot's second test, which runs it, needs a harness this fork has not.
10. **While a quick save waited for its autosave, the pad's reads waited for the Commit.** They took the save's lock, which
    a Commit holds for its whole time, on the game's main and job threads: a hitch of 10 to 55 ms at each quick save. The
    count is read without the lock now. `tests/test_totk_quicksave_overlap.py`.

None has a switch: each only changes what happens after something already went wrong, except 1 (a close may take up to a
second longer after a write to the save) and 10.

## Left out

- **H024, the pause at each save.** The Commit is not on a thread a frame waits for: in all the kept logs of runs, the
  publishes in play are on the game's own save thread `gmd::SaveDataMgr` (114 of them, 14.3 ms on average, 55.0 at most, 22
  over 16.7 ms), which gives its virtual core away meanwhile; the others are the boot's. TotK Recomp's 95 to 135 ms were on
  the game thread. The one wait of a frame's thread on it was fix 10. Moving it to a worker would weaken what the game is
  told (a Commit that answers before the save is on the disk) for no frame won.
- **The journal's rename without a second try** (`save_journal`): the game asks for the Commit again by itself.
- **A word on the screen when a save fails**: the host has no message of its own to show in the picture; that is a feature.
- **The window closed within half a second of F6**: the autosave is waited for, its copy to the quick save's folder is not,
  so F7 later loads the quick save before it. The autosave itself is in the game's list.
- No bug proven in the camera, frame step, dynamic resolution, display, fog, quality, heap, texture, pick, layout, porter and
  button-picture code, `totk_taa.h`, `totk_picture.h`, the zstd decode, the `totk.*` value sites or the scripts.

## Suspected, not proven

- **A full disk may keep the save thread busy**: the game's loop has no pause, and each try copies the slot again. A run with
  the profile on a nearly full small volume would show it: the `fs: save: the save could not be written` count against the
  time, and the frame times beside it.
- **The redirect's 10 s on a very slow start of a load**: the clock begins at the last press. A run on a slow PC would show
  `quickload: slot reads go to the save again (the presses did not reach the load` followed by a load.
