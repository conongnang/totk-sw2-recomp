# Branch fix/realtime2: what was left of running TotK above 60

Continues [branch-realtime.md](branch-realtime.md) (next-steps part 1). What this branch changed, each site with its
Switch 1 1.4.3 counterpart, the runs and what they showed, what is ruled out and what is left. Written 2026-12-04.

## What changed

### The climbing speed: `totk.climbFactor`

TotK Recomp's set `climb` (1.4.3 `main+0x1f497f4`, the `fmov s1, #2.0` in the climb controller's velocity step
`main+0x1f49754`). The Switch 2 main has the same code at **`f_81ff8e70`**: `r = [vfr]+0` in s8 (the frame-rate object
`[0x83c45728]`, reached through `f_80378acc`), and below r = 1 the factor `1.272 + 2 * 0.5945 (1 - r)` (the constants are
literal loads from `0x82e21344` and `0x82e21764`, which is why fix/realtime's movz/movk search missed them), clamped to
[1, 2] by `fmov s2, #2.0; fcmp; fcsel; fcmp; fcsel s0, s0, s2, mi`. At 120 fps r is 0.25 and the factor sits at its 2.

The site is an `engine` callback **after `fcsel s0, s0, s2, mi` at `f_81ff8e70+0xb0`** (guard: `ldr s8, [x0]` at +0x70),
`hos_site_totk_climb` in `host/totk_frame.c`: while `frame.vsyncs` is not 0, s0 = max(s0, g(u)) with u = max(the frame's
own 30 Hz ratio (vsyncs / 2), r) and g(u) = 0.66265 / u + 0.4982 + 0.0848 u - 16 max(u - 0.5, 0), at most 8: TotK
Recomp's fit, folded in the same way (their fold `s0 = max(s0, g); s1 = max(2, g)` before the game's min is
max(clamp(v), g)). g is under the shipping factor for u >= 0.5, so 60 fps and slower, and slow motion at 60, keep the
game's factor bit for bit. It runs once a frame while Link climbs. `HOS_TOTK_PEEK=1` logs what it saw once a second.
Test: `tests/test_totk_highfps_fixes.py`.

### Fades above 60: `totk.fadeMesh*`, `totk.fadeActor*` and the rule `floor_u32`

Not on the task list, found on the way: TotK Recomp's set `fade` (1.4.3 `main+0x0a7ac4`, `main+0x95dd24`,
`main+0x6155e4`, `main+0x615660`; MacNativeGames' `patch_fade_increment`). The distance/LOD mesh fades and the pre-actor
fades add `trunc(2.1 * ratio)` to a counter each frame: 1 at 60 fps (ratio 0.5), **0 above about 63 fps**, where a fade
stops and its object stays translucent or unseen. The Switch 2 main has five of them:

| Site | Switch 2 | The code |
|---|---|---|
| `totk.fadeMeshA` | `f_80089ae0+0x3cf0` | `mov/movk w8, 2.1; fmov s1; fmul s0, s0, s1; fcvtzs w8, s0`, then `ldrb w9, [x25, #0x9e]; add; strb` |
| `totk.fadeMeshB` | `f_802c51a4+0x1c8` | `ldr s0, [x8, #0xa0]` (2.1 at `0x82e220a0`); `fmul`; `fcvtzs w8`; the byte at +0x9e |
| `totk.fadeMeshC` | `f_80a166b4+0x178` | the same, +0x9e |
| `totk.fadeActorA` | `f_8075b728+0x8c` | `fcvtzs w10`, added to +0x3c with a `cas` |
| `totk.fadeActorB` | `f_8075b728+0x118` | the same, its second path |

Each is an inline rule of a new template, **`floor_u32`** (`game/crates/site-table/src/table.rs`,
`builder/crates/edits/src/site.rs`, `docs/dev/reference/hooks.md`'s table): `out = max(out, value)`, unsigned, the W
write zero-extended; value 0 is off. The value `totk.fadeFloor` (`hos_totk_fade_floor`) is 1 while the real-time step is
on. As TotK Recomp's, a fade then moves one step a frame above 63 fps, so it ends sooner at 120 than at 60 (twice as
fast); the game's own at 60 and below. The lifter's test (`builder/crates/lift/src/tests.rs`, Linux only) has a
`floor_u32` case.

### The step's 1/240 s floor no longer runs the game fast

Run rt2-unc (uncapped, so the cap of 240) read speed 1.011-1.013 at 232-235 fps: the 5-frame mean of jittery intervals
dips under 1/240 s and the floor gave those frames more time than they took. `totk_step_sample` now keeps what the floor
gave ahead as owed (at most 0.25 s) and takes it back from the next steps above the floor, never one under it: the game
keeps the wall clock's time and the floor still holds. The floor is TotK Recomp's rule (Havok); only its time accounting
changed. Test (`test_totk_frame_step.py`): frames of 3 ms and 6 ms in fives, 1.892 s of game time for 1.800 s of wall time
before, within 1 % after. Not run in the game after the change.

### The Frame generation by row in TotK

FSR 3.1 FG takes its depth and motion from the frame chain (`gpu/vk/vk_fsr3_inputs.h`: the scene camera in uniform buffer
3, as Ocarina of Time's is), which TotK does not give (`branch-dlss.md`: no motion-vector target, no temporal pass). Run
rt2-fg2 (Fixed 2x, cap 60): `vk: fsr3fi: of the last 600 presents 0 made by FSR 3.1, 600 without its inputs (the
renderer's own made them)` on every line, `frame interpolation: 301 sets` each 5 s: frame generation runs on TotK, but
always as the Built-in (colour-only) interpolation, whatever the row says. Motion vectors for TotK are the temporal work
of `branch-dlss.md` part 1, not this branch's. So the row says so now: a line on Frame generation by when FSR 3.1 FG is
chosen (or is the default because DLSS FG cannot run here) and the maker running is the built-in one (`status.fgMaker
== 1`): "FSR 3.1 FG gets no depth and motion from this game, so the renderer's own (from the picture alone) makes the
frames." (`game/mods/graphics/mod.toml`, translated in the menu's 13 string files, test
`fsr_fg_without_its_inputs_says_the_built_in_makes_the_frames`). It reads the renderer's status, so it is right for any
game that gives FSR no inputs and says nothing where FSR makes the frames. What the made frames look like was not
judged: the screenshots are the game's frames.

### `HOS_TOTK_PEEK=1` (diagnostic)

Every 5 s with the `totk:` line: the frame-rate object `[0x83c45728]` (+0, +4, +8, +0xc, +0x10, +0x14, +0x168, +0x1c0)
and the time object `[[0x83ac2c78]]+0xc8` (+0x28, +0x38). Build 6fc84352's addresses, behind the TotK gate.

## Ruled out

- **Hair and cloth need no fix on the Switch 2 Edition.** The four places of TotK Recomp's set `cloth` are all here: the
  inline clock in `f_805290a0` (`str s10, [sp, #0x364]; ... fmul s0, s10, s0` at +0x1428, the same stack slot as 1.4.3
  `main+0x246eac`) and in `f_80426460` (+0x630), and the out-of-line update `f_80581af0` called with `s2 = factor / 30`,
  `s3 = factor` from `f_805290a0+0x3ce0` and `f_8056ba40+0x3e8` (its third caller, `0x82bfb674`, passes measured time).
  But the factor is `[vfr+0x10] * [vfr+0x168] * [vfr+0x1c0]`, and the peek (runs rt2-1, rt2-2) reads **vfr+0x10 = 0.25 at
  120 fps** (the same as vfr+0, the 30 Hz ratio; +0x168 and +0x1c0 are 1.0): the clock is already `{seconds = the frame's
  seconds, ratio = the frame's 30 Hz ratio}`, following the real-time step. Scaling it again (what the branch first
  built, four sites and a value) would have run hair and cloth at half speed at 120. Removed before any commit.
- **The time-of-day clock does not run fast at 120** (for fix/bloodmoon): run rt2-3, cap 120, Kakariko: the HUD clock went
  from 6:55 PM (present 9600) to 8:15 PM (present 16320), 80 game minutes (5-minute steps, so +-5), in 90.2 s of wall time
  between those presents (the present trace), about 6 s of it in the weapon menu, which stops the clock: about 84 s of
  play for 80 game minutes, TotK's 1 game minute a second, at 70-120 fps. The host's `totk:` lines say speed 1.000
  throughout. The time object's +0x28 froze at 119.461 during rt2-2's Blood Moon load (the game stops it there).
- The cooldown site works as placed: see the runs (four weapon switches in a row at 120 fps).

## Runs

All from the pristine test save (`profile-totk` or a copy, `-Pristine`), the Kakariko slot by the save list
(`55:A,59:A,62:B,65:DOWN/300,68:A,71:A`, wall clock: the frame clock would run the script twice as fast at 120), then
a walk, four weapon quick-switches (`RIGHT/1500` with `RRIGHT` 0.6 s in), more walking.

| Run | Settings | What it showed |
|---|---|---|
| `rt2-1` | `HOS_FPS_MAX=120`, peek, presses at 40 s | the presses came while the game read no controller (40 s of a cold start): stayed on the title. The peek: vfr+0 = vfr+0x10 = 0.25, +0xc = 120 (fps), time +0x38 = 0.25, +0x28 = 120 |
| `rt2-2` | the same, presses at 55 s | Kakariko, 110-120 fps, `speed 1.000`. **Four weapon switches in a row**: the quick-select bar opened four times, each time on the weapon after the last (the cooldown site, at 120 fps). Then a **Blood Moon** (a panic one, at 7:40 PM) and a black loading screen with its icon for the last 33 s of the run, the game presenting at 120 fps and its time object stopped; not seen to end within the run's 180 s |
| `rt2-unc` | the profile's Game frame rate cap Uncapped (`frame_rate_cap = 6` in its `settings.toml`), peek | `vi: TotK's frame rate cap stops at 240 (the cap asked 1000)`; the title 195-235 fps, the world 66-163 fps (CPU-bound; other agents' builds shared the CPU), speed 1.000; **at 232-235 fps the speed read 1.011-1.013**: the step's 1/240 s floor (on the 5-frame mean) gives more than the wall time once single frames come faster than 240 a second. The same route ended on the tree again, still at the run's end: no climb factor line (the velocity step runs only while Link moves) |
| `rt2-cap90` | the profile's cap 90 (`frame_rate_cap = 1`), the shrine (Continue) | 90.0 fps, speed 1.000, every 5 s line but the load's |
| `rt2-fg` | the profile's `frame_generation = 2` | not read: a choice is stored by its name (`game: the settings file: system/graphics.frame_generation: a number for a choice`), so the default (Off) ran. The cap is read as a number (its values keep their INI numbers) |
| `rt2-fg2` | `frame_generation = "Fixed"`, multiplier 2, cap 60, the shrine | 60.0 fps of the game's frames, `frame interpolation: 301 sets` a 5 s, **FSR 3.1 made 0 of 600, all by the renderer's own** (above) |
| `rt2-climb120` | `HOS_FPS_MAX=120`, peek, a walk with no weapon switches | Link climbed the pole of a stall (the stamina wheel, present 12600) and fell into the pond. **The site ran while he climbed**: `climb factor: r 0.2882, the frame's ratio 0.2882, the game's factor 2.0000, the fit 2.8222` (a 104 fps frame: the factor raised from the flat 2 to the fit), and on a slow frame (r 0.92) the game's 1.36 kept |
| `rt2-climb60` | cap 60, the same script (main's run script) | the same presses took Link to the tree instead (wall-clock input, so the route differs): climbing it, `r 0.4998 ... the game's factor 1.8667, the fit 1.8664` and the like: **at 60 the fit stays under the game's factor, which is kept bit for bit** |
| `rt2-3` | the same build plus the fade sites | Kakariko; switches again; Link ended on a tree (climbing: "Jump / Let go"). No Blood Moon this time. The world ran 70-82 fps at cap 120 (other agents' builds shared the CPU); the title and menus 119.7 fps, sd 0.9 ms |

## Left, and where to look

- **Climbing at 60 and at 120 to the same height in the same time** was not shown: the scripted input runs on the wall
  clock, the load takes a different time each run, and the two runs went different ways (a stall's pole at 120, a tree
  at 60). What is shown: the site runs while Link climbs, raises the factor above 60 and leaves 60 alone. The fit itself
  is TotK Recomp's, measured on the replayed ladder climb at 120 and 240 fps on the same code. For the comparison, an input
  recording (`HOS_INPUT_PLAY`, recorded at a wall or ladder) played at both rates.
- **A trampoline** was not reached (no save slot is near one): `totk.bounceTest` is placed and not seen in a run.
- **Charged attacks at 120** were not tried (the spear fix is not found, above).
- **Pacing at 120 in the world**: with other agents' builds and games on the PC, the world ran 70-120 fps at cap 120
  (rt2-2 110-120, rt2-3 70-82), so frame-time numbers from these runs say more about the shared CPU than the game. The
  title and menus at 120: 119.7 fps, sd 0.9 ms, p99 8.8 ms, the 1 % lows (70 fps) the screenshots' hitches (a shot every
  240 presents costs about 10 ms). A clean measurement wants main's run script with `-Exclusive` and no screenshots.

- **The attack hit list read empty on charged spear hits** (1.4.3 `main+0x2906d98`, `main+0x2906dc0`): not found. A
  search over the whole main for two `cbz`/`cbnz` to one target followed by a call taking a stack slot and a reload of a
  count from the stack finds nothing like it; the Switch 1 code (to read the function's shape) was not extracted, as the
  dumps are read only. Without the 1.4.3 function the shape is too vague. In the recompiled code a stale slot is a stale
  pointer, which may not fault as it did on TotK Recomp.
- **Thunderstorm lightning** (TotK Recomp's set `lightning`, 1.4.3 `main+0x62b1fc..`): per-frame chances (0.013333,
  0.01) drawn each update, so distant bolts come twice as often at 120 as at 60. Its 0.013333 is at `0x82e22428`; its
  loads were not found (not a plain `adrp`+`ldr`). Same for the **Tenbez Shrine launchers** (set `shutter`: the Switch 2
  Edition reads `SpeedForOunce`, tuned at 60, and the ball still leaves slower at 120).
- The Blood Moon load in rt2-2 that did not end within the run: fix/bloodmoon's.
