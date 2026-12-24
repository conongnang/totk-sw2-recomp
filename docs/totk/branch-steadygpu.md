# fix/steadygpu: the renderer steadier, and messages that help

Upstream commits: L = Longshot, T = TotK Recomp. Nothing here was run in the game: every check is game-free.

## 1. Fewer pipelines compiled in play on AMD (L 3a526f324)

- Fault: on AMD's Windows driver the pipelines loaded at create are noted with the blend state they had; a first draw with
  another blend state missed them and asked for a new pipeline, though blend is dynamic there.
- Change: such a probe is put off to the first use and asked again with the prepared blend state (`gpu/vk/vk_draw.cpp`,
  `vk_programs.cpp`). `RX_VK_PIPE_RETRY_NOTE=0` is the old way. Only AMD's proprietary driver with dynamic blend state.
- Check: `tests/test_saveload_warm_cache.py` case 6b; 11 checks fail without the call.
- Not proven: the gain. Stage libraries are on for TotK, so a miss here is mostly linked fast and compiled behind it, and
  the gain is smaller than upstream's. Needs an AMD card.

## 2. A notice when Windows runs out of memory (L 446e1064d)

- Fault: a refused allocation in the game's Rust ended the program with no word; C and C++ already waited and said so.
- Change: the Rust allocator waits as they do (100 tries, 50 ms apart), then shows the same notice and logs FATAL
  (`game/crates/host-sys/src/alloc.rs`). No switch: only a refused allocation takes the path. The notice is in English, as
  it was.
- Check: `tests/test_host_alloc_wait.py`, host-sys' and crash's tests. In a run: `HOS_TEST_ALLOC_REFUSE=Rust`.

## 3. Messages that help

- **Lost or hung GPU** (L 8269035c8): the last line sent Windows' players to dmesg; it now says to restart the PC.
  **Its fault report** (L 42f7fa63f) was dropped with no line when the driver answered VK_INCOMPLETE; what came is said now.
  `tests/test_lost_gpu_messages.py`, with mutants.
- **The crash window** (issue 12): its text reached no log for players. The builder now writes it as the last line of the
  run's log (`[builder crash] the crash window: ...`) before the window opens; that log is what a bug report attaches. The
  driver's reason says to restart the PC first (L 8283a504f). Crate `crash`, `the_windows_text_is_kept_in_the_runs_log`.
  Not covered: windows shown when no game was started ("could not start the game ..."), which have no run log. Which window
  issue 12's player saw is not known.
- **A game file the drive cannot read** (L 8699dba8f): a refused read had no line in the log and the game waited for good.
  The log now has the place, the reason and the error (`romfs: the game file could not be read`), and the player is told
  once, on a thread of its own, unless `HOS_HEADLESS` is set. A zstd-stored file that does not decode is said too.
  Upstream's advice to build again from a copy does not fit: our picker opens only when the profile names no copy, so the
  text says to change `"game"` in `profile.json`. `tests/test_romfs_unreadable.py`: a real refused read (a locked range),
  with mutants. Help: `docs/user/common-issues.md`.
- Languages: the texts around all of these are English only, so none was translated.

## 4. Discarded pixels stop (audit R011; T c8b88f7), off

- Gap: Eden emits every KIL as a demote, so a discarded pixel runs the rest of the shader.
- A pass in Eden's recompiler moves the translator stamp: every player's translated programs are dropped and prepared
  again (about 4 minutes and 1 GB on this project's PC). Out of proportion for a gain nobody has measured.
- So the change is made in the SPIR-V the driver is handed (`gpu/vk/end_discards.h`, called in
  `extern_guarded_shader_module`), as T does it: the stamp, the kept programs and the shipped list stay. A demote becomes
  `OpKill` where no derivative, implicit level of detail, quad or subgroup operation, interlock or helper question can run
  after it, loops and calls followed. Storage writes need no rule: a demoted pixel's are dropped anyway.
- `RX_VK_DISCARD_ENDS=1` turns it on. Off, nothing is looked at.
- Check: `tests/test_end_discards.py`: 23 shaders, each changed module valid for spirv-val, each part of the rule taken out
  fails a case.
- Not proven: how many of TotK's shaders it touches, the gain, the picture. On, the driver compiles those pipelines anew
  (the prepared ones no longer match), so compare only after a pass over the same place. The preparation does not know the
  switch: before it becomes a default it has to go into `warmed_stamp` (the driver's part made again, not the translation).

## 5. GetCommandMemoryUsed after CallCommands (audit R002; T 054390e, 7795c0a): already here

`73b10a66b` ported it (docs/totk/branch-batch2.md): a call adds no command memory and 24 bytes of control memory a handle, a
copy its recording's hardware size. `tests/test_nvn_call_memory.py` passes. The audit's table still lists it as open.
