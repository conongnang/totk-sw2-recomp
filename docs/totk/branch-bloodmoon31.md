# fix/bloodmoon31: a Blood Moon at every tower launch (GitHub issue 31)

Branch `fix/bloodmoon31` (worktree `D:\git\totk-sw2-wt\bloodmoon31`), 2026-12-29. The report: each jump from a tower toward
the dragon with the Master Sword starts the Blood Moon, and Link is back at the tower's base. No version, log or settings.

**Not reproduced, and no cause shown.** Nothing was changed in how the game runs. The log now says why a Blood Moon came,
and two switches measure and test it. The next report with a log should decide it.

## What the game does (read in its code, build 6fc84352)

- Every frame the world manager checks its limits (image `0x820861d4` to `0x82086558`). Any one reached sets a bit at
  +0x218, and any bit asks for a Blood Moon (`0x8208fffc`). The bits stand for the letters after `MSF` ([branch-bloodmoon.md](branch-bloodmoon.md)).
- **Reason R** is set by the resource manager's eviction (`0x80962410`, the bit at `0x80962d64`). It keeps the resources
  nobody uses in a list and lets go of them while the free room is under its target, 40 MB. The list empty and the room still
  at or under 10 MB: R. So about 40 MB free is how the game always runs, and says nothing. What counts is how much it
  could still let go of ("idle resources" in the new lines).

## Runs

Test save (`-Pristine`), Lookout Landing's Skyview Tower, 1440p, 60 fps where nothing else is said. The script walks Link to
the console and launches him. `80:X,80.5:LUP/60000` then glides (`max60`); the other launches glide 12 s, dive, open the
glider and land. "Fewest idle" is from 2,300 presents on.

| Run | What | Blood Moons | Fewest idle |
|---|---|---|---|
| `l1` | the game's distances, launch and a 30 s glide | none | 1,127 |
| `max60` | Grass distance 200 %, Shadow distance 400 %, launch and a 90 s glide (`HOS_TOTK_DRAW_DISTANCE=3` was refused: it takes 150) | none | 1,126 |
| `dd60` | the same and Draw distance 150 %, launch, dive, landing | none | 904 |
| `w120` | Draw distance 150 %, cap 120 (about 120 fps) | none | 315, as the save loaded; 1,058 from there on |
| `dd240` | the three distances, cap 240: 72 to 144 fps, so the frame-clocked script missed the console and **there was no launch** | none | 315, the same |
| `less300`, `less450` | the game told it has 300 and 450 MB less room | 6 `MSF R` each, from the load on; no launch | 0 |
| `ddless300`, `ddless450` | the same with the three distances | 6 `MSF R` each | 0 |
| `more512` | 512 MB more, with a fault in the switch (below) | none | 5,684 |
| `more512b` | 512 MB more, the switch fixed | none | 5,439 |
| `fin300` | the committed log lines, 300 MB less | `MSF R` and the new lines | 0 |

- **In the air the game needs less, not more**: the idle resources rise from about 1,150 at the console to 3,000 to 4,800 in the
  glide, as the ground's actors go. They fall again in a dive (904 at the least).
- **What Lookout Landing needs**: with the idle list empty, all that is mapped is in use. That was 901 MB at most with the
  game's distances and 919 MB with the three raised. The room is about 1,077 MB and the limit 10 MB, so some 165 and 150 MB
  are spare there. The three distances together cost 18 MB there; which of them was not separated.
- The other limits stayed far off in every launch (P 95 of 547 at most, Bd 275 left at least, Cs under 60 of 6,144, Rr under 800 of 8,192).
- The logs of the user's own play (read only): none of the six has an `MSF`. The longest with Draw distance 150 % and
  Grass distance 200 % is 71,640 presents (about 10 minutes of 5 s lines).

So the guess that a launch, or this port's distances, runs the game short does not hold at this tower. It is not ruled out
elsewhere.

## What it could still be (none checked)

- **A scheduled Blood Moon.** A save made shortly before a due midnight would give it again at each load, tower or not.
- **A mod**, larger textures or models above all: these are the resources the room is for.
- **Another place**: a tower over a denser area, sky islands or the dragon itself, perhaps with Draw distance raised.
- **An old version**: 0.1.0's fault (fixed 2026-12-04) looked just like this. The report names no version.

## What was changed

- `host/totk_shortage.c` (new). At an `MSF`:
  `totk: the game starts a Blood Moon because it ran short (reason R): resource memory 876 MB mapped, 0.0 MB free (target 40.0,
  limit 10.0), 0 idle resources; P ...`, then `totk: settings then: Draw distance ... Grass distance ...`.
  When the Blood Moon's movie opens: `totk: a Blood Moon begins, 3 s after the game ran short` or
  `totk: a Blood Moon begins, and the game had not run short: its own schedule or story`.
- `HOS_TOTK_SHORTAGE_TRACE=<s>`: those figures every so many seconds.
- `HOS_TOTK_ROOM_MB=<MB>`: the game is told it has that much more room, or less with a minus, once its heap is made (the heap
  stayed 8,638 MB). Off by default. The first version took it off a figure that stops at the console's total, so with more room
  the game mapped 1,824 MB and would not have stopped; fixed, it held at 1,549 MB of the 1,589 allowed.
- Tests: `tests/test_totk_shortage_log.py`, `tests/test_totk_room_switch.py`; five fixtures got stand-ins for the new calls.

More room is not given by default, as no run shows it is needed. If a report's log says `MSF R` with 0 idle resources and
no mod, `HOS_TOTK_ROOM_MB=512` is the thing to try, and then a bounded default.

## What to ask the reporter

1. The version, and the log of a run in which it happened (0.6.2's already has `game: MSF` and the letter; the new lines need the next release).
2. The Draw, Grass and Shadow distance, the frame rate cap, and any mods.
3. Which tower, and the time of day in the game when it starts. Near midnight points to the schedule.
4. Whether it still comes with Draw distance at the game's and no mods.

## Not checked

The dragon and the Master Sword (the test save's quest state and the dragon's place were not looked into), any other tower, a launch
above 120 fps, a scheduled Blood Moon (so its new line was seen only in the test, not in the game), mods, long play before a
launch, and `HOS_TOTK_ROOM_MB` beyond one 150 s run.
