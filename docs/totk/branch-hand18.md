# fix/hand18: Ultrahand in the first shrine (issue #18)

The report (2026-12-23, RX 7900 XTX, Ryzen 5800X3D, Windows 11, "v0.5.0"): Ultrahand does nothing in the first shrine, the item
does not turn green. The attached log is from v0.4.2 and very probably ends before Ultrahand is obtained, so it cannot show the
failure itself. It does show the driver, and that is the cause.

## Cause: AMD's driver 26.12.1

- The log: `driver 0x8001a8`, `AMD proprietary driver 26.12.1 (LLPC)`, dynamic blend state on.
- The same person reported the same on TotK Recomp, issue #1971: Ultrahand stopped on the day Adrenalin was updated. Its
  maintainer found 26.12.1 to break it and 26.11.2 to work, with several users confirming its fix (ac694d74).
- The fault: that driver's LLPC compiler leaves the fragment shader's output 1 out of a pipeline whose colour slot 0 has no format
  while the blend state is dynamic.
- Here: 16 pipelines in this PC's saved list have slot 0 empty, an RGBA16 target at slot 1 and depth. RGBA16 at 2560x1440 is the
  object-ID picture, from which the GPU finds what Ultrahand, Fuse, Ascend and Recall aim at
  ([branch-ultrahand.md](branch-ultrahand.md)). Blank, it holds no target.
- **Not shown on the driver itself**: this PC has 26.11.2 (RX 9070 XT), where Ultrahand works.

## Fix

`gpu/vk/null_attach.h`, `null_view` in `gpu/vk/vk_draw.cpp`: on AMD's LLPC compiler an empty colour slot below the last bound one
gets a dummy attachment (R8, writes masked, neither loaded nor stored), and the pipelines name its format. The pipelines' keys and
saved notes keep the slot empty, so nothing saved goes stale. On by the driver's compiler, not its version
(`device_policy.h` `null_attach`); `RX_VK_NULL_ATTACH=0` or `1` forces it. The log says `an empty colour slot gets a dummy
attachment` at the start and `a dummy attachment of WxH` for each image made.

For a player on a version without it: driver 26.11.2, with `%LOCALAPPDATA%\AMD\VkCache` emptied.

## What the attached log shows

- It is from **v0.4.2**, not the v0.5.0 the report names.
- 101,040 presents over 305 five-second windows: about 25 minutes, most of it the opening and a movie, then about 6.4 minutes of
  play. The scenes at the end have 2,500 to 4,800 draws, as outdoors.
- The cap was **60** in all of the play. 240 shows only while the Insert menu is open.
- `totk: ability target: first reached` never appears (written by default since v0.4.0), no ability or pick target was dropped, 0
  programs failed, none of the pick's programs is named. Draws left out while their pipelines compile: 6 a frame at most, for a moment.
- So it very probably ends before Ultrahand is obtained. That is a reading of the scenes and of the missing line, not a proof: the
  line would also be missing if the ability never found a target.

## The candidates looked at before the driver was found

| Candidate | State |
|---|---|
| A regression since v0.4.2 | **Open, first to test.** The checks of Ultrahand by hand (2026-12-07, 2026-12-10) are older than v0.4.2, which changed how the lifter keeps callee-saved registers (d935bcf13), and than the submission and storage buffer changes after it (94bf82abe, 25aa8727c). Weakened since: both of the maintainer's play logs of 2026-12-23 (`work\play-profile-play.err`, main 1bb19eddb, and `.1.err`, 3dbd2dedc; RX 9070 XT) have `ability target: first reached` and `first target checked`, on builds with the register change. The site serves Recall as well as Ultrahand, so it does not say which was used |
| A lowering fault in the pick's programs, mended on main after v0.5.0 | Open. a1221f83b (a wide STG of RZ wrote its own address), cd5be02da, 613fd309f and dc18dda7f are address arithmetic and stores, what these programs do. Not checked against them: no copy of the programs was at hand. It would show as v0.5.0 failing and main working |
| AMD's RDNA 3 compiler | **The cause, by its driver's version** (above). It is LLPC on RDNA 4 too |
| The first shrine itself | Open: earlier checks were outdoors. The save below is for it |
| 240 fps | No support: this log's play was at 60. Not run at 240 |
| A draw left out while its pipeline compiles (fix/vanish18) | Does not explain a lasting failure. 713432e014cd6063 writes memory, and such draws wait for their pipeline (`vk_draw.cpp` `writes_memory`); the ID target's draws are left out only until theirs is built. A program that fails for the whole session would, and is logged |
| The list's write-back or read | Nothing wrong found by reading: a binding this small is always written back, and only the 0x3980-byte block is read without its wait |
| `totk.abilityTarget` under v0.4.2's register rule | Ruled out by the compiled code of `f_81c69a2c` (main's build): x21 is read back after the callback, x19, x20 and sp are kept. Of the engine's callbacks for TotK, none reads a callee-saved register its site does not name |
| A guard that drops the target | Not in this log: a drop is logged by default |

The game code that reads the two 64-byte lists was not found, so what it does with them is not checked.

## The log lines

`gpu/vk/pick_watch.h`, on by default for TotK's build, `RX_VK_PICK_WATCH=0` turns it off:

- `vk: TotK: Ultrahand's candidate list is drawn into <address>, <n> bytes`: once a buffer.
- `vk: TotK: Ultrahand's candidate list read <n> times: <m> with an object in it, <k> before any GPU result came back there`: the
  first read, the first with an object, and every 3,600 reads.

| The log has | Then |
|---|---|
| no `drawn into` line | the pass was never drawn, or its program does not write through a storage buffer descriptor: look at whether 713432e014cd6063 is in the log |
| `drawn into`, no `read` | the game never reads the list back |
| reads, 0 with an object, though an object was aimed at | the GPU side: the ID target, the reductions or this program |
| reads, most `before any GPU result` | the write-back (looked at by the page, so a neighbour's result in the page hides it) |
| objects, no `ability target: first reached` | the game's side: the lifted code or a site |
| objects and the ability target line | aiming works: the highlight's drawing or the grab |

## Checked

- `tests/test_pick_watch.py` (new), `test_switch_table`, `test_invalidate_quick`, `test_readback_late`, `_part`, `_early`, `_settle`,
  `test_recorded_wait_flush`, `test_wb_learn`, `test_wb_spans`, `test_direct_buffer_writes`, `test_late_fix_build`,
  `test_nvn_null_pool`, `test_draw_side_effects`, `test_no_stutter`, `test_totk_guards`, `test_totk_pick_guard`: pass.
- `test_readback_wait_bounded` does not compile with `--cxx clang++`, on main's code either.
- `vk_draw.cpp` and `vk_replay.cpp` compile with the build's own flags (without its profile data). No game build, no run: that the
  lines appear in the game is not verified.

## Run on 2026-12-24 (driver 26.11.2, the dummy attachment on)

Runs `hand18-60` (the sweep below), `hand18-off` (`RX_VK_NULL_ATTACH=0`) and `hand18-live` (steered). The game takes the edited save and
puts Link at the shrine's start, not at the position written, so the sweep only sees the floor. Steered: walk through the arch
(`46:LUP/2600`), open Ultrahand, `LUP/1800`, `MX=2/2000`, `MY=1/800`, `MX=2/1100`, `MY=1/500`: the board on the right turns green, the log says
`candidate list read 2653 times: 1 with an object in it` and `ability target: first reached`, and A lifts it.

## The run

The save, `work\profile-ukouh` in this worktree (not tracked): the test save with `slot_05` alone, its map changed from Dungeon123
to **Dungeon060, Ukouh Shrine**, Link at (17.5, -15.9, 5.0), yaw 2.439, toward the stone board at (23, -16, -1.5), about 8.5 m
off; another board is at (25, -18, 22). In `progress.sav`: the map's name at 0x53bb8, the position at 0x533dc, the yaw at 0x34f7c.
The game takes both the edited map and a save folder with this slot alone; the position is not used.

Copy it before the worktree goes, and again before each run (the game may save over it):

    robocopy D:\git\totk-sw2-wt\hand18\work\profile-ukouh D:\git\totk-sw2-recomp\work\profile-ukouh /MIR

Never with `-Pristine`, which puts the test save back. At the cap of 60 (the default):

    & D:\git\totk-sw2-recomp\scripts\totk_run.ps1 -Name hand18-60 -Profile profile-ukouh -Seconds 150 -FastUntil 1250 -Shots -ShotEvery 30 -Env @{HOS_INPUT_DEVICES='script'; HOS_TOTK_PICK_LOG='1'; HOS_INPUT_SCRIPT='21:A,23.5:A,25.5:A,27.5:A,29.5:A,55:L/2500,55.6:RRIGHT/1500,62:MY=1/4000,67:MX=-2/3000,71:MX=2/6000,78:MX=-2/3000,82:MY=1/4000,87:MX=-2/3000,91:MX=2/6000'}

At 240, by the wall clock (the frame clock would press four times as fast):

    & D:\git\totk-sw2-recomp\scripts\totk_run.ps1 -Name hand18-240 -Profile profile-ukouh -Seconds 200 -Shots -ShotEvery 120 -Env @{HOS_FPS_MAX='240'; HOS_INPUT_DEVICES='script'; HOS_TOTK_PICK_LOG='1'; HOS_INPUT_SCRIPT='40:A,44:A,48:A,52:A,95:L/2500,95.6:RRIGHT/1500,102:MY=1/4000,107:MX=-2/3000,111:MX=2/6000,118:MX=-2/3000,122:MY=1/4000,127:MX=-2/3000,131:MX=2/6000'}

- Shots: the shrine, the wheel on Ultrahand, then the sweep: down, left, right, down again. A board under the crosshair must be
  highlighted. The sweep is a guess; steer with `HOS_INPUT_LIVE=<main>\work\shots-<run>\live.txt` and press A on a highlight to grab.
- Log: `Ultrahand's candidate list`, `ability target`, `ability: first target checked`, `ability target dropped`, `FATAL`.
- If it fails on main at 60: `RX_VK_LOG_READBACK_AFTER=<a present in the sweep>`, then the same save on builds of v0.4.0 and v0.5.0.
  If it works on main, run v0.5.0: failing there means it is mended already.

## What is left

- A run on driver 26.12.1, by the reporter or by updating this PC's driver: the only proof of the fix.
- From the reporter: a log of the version that fails, with Ultrahand held on an object for a minute, so the counts are in it.
