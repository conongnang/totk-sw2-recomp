# Branch fix/cameras: the mouse on TotK's other cameras, and the free camera

What this branch changed, each site, the runs and what they showed, and what is left. Written 2026-12-10, on
fix/gameplay60 (which added `totk.orbitState`).

## What changed

fix/camera gave the free orbit, the aiming camera, the Purah Pad camera and the ability camera the mouse in degrees
(0.08 a count at sensitivity 1); every other camera took it only as a linear share of the stick through
`totk.cameraInput`, at that camera's own stick speed. This branch ports the rest of TotK Recomp's `mouse_direct` list
(`recomp/patches-v143.txt` lines 190-261, `runtime/mouse_direct.c` `camera_load` and `load_sites_143`) and its free
camera (`freecam` set, `runtime/freecam.c`). All of it is in `host/totk_camera.c`.

- **One load machinery for every camera.** The aim, finder and ability callbacks are now rows of a table
  (`LoadSite`: mode, axis, role, input register, loaded register, flags) run by one `camera_load`, as TotK Recomp's.
  Per axis: the stick's load gets the pad's part only, the base angle's load gets the mouse's degrees once a sample. New
  roles and flags from TotK Recomp: `ROLE_BASE_KEEP` (lock-on reads its turn twice), `ROLE_SHARE` with `KEEP_STICK`
  (shield surfing and the wakeboard square their stick for the pitch: the stick stays the game's, the turn made from it
  is cut to the pad's share `K * -p|p|`), `EPSILON` (a stick load that is also the mode's input test gives +-1e-12 in the
  mouse's direction when the pad is at rest), and a W-register load (the waterfall's yaw is loaded as bits into w8).
- **The Scope** (the right stick's click, "Scope / Place pin") is the aiming camera on this build (`f_8248eca0`, the
  `totk.aim*` sites of fix/camera): it already turned by the mouse in degrees, and the runs show it. The function
  TotK Recomp names AimingTelescope (1.4.3 main+0x23c08ac, S2 `f_82490c48`) is not what the Scope or the bow's zoom
  runs; its sites (`totk.scope*`) are placed as TotK Recomp's, but which camera it is stays open.
- **The cameras now turned in degrees**: AimingTelescope (`totk.scope*`), the horse, lock-on (the offset from the target), the bow drawn while
  locked on, shield surfing, the wakeboard, wall climbing (Tail), climbing an object (ClimbObj), climbing a waterfall
  (its yaw; its vertical axis moves the camera's height and keeps the mouse as stick), and the two dialogue cameras
  (EventMultiTalk, EventTalkManual).
- **Not sites** (TotK Recomp's `ROLE_WATCH` loads, which only log): lock-on's input test, the waterfall's height and
  HorseLockOnEmpty (ZL on a horse with nothing targeted maps the stick's position to an offset that returns: no degrees
  a count to give). They keep the mouse as the stick share, as TotK Recomp does.
- **The free camera**: with the Debug tab's **Free camera** row on (behind Debug tools, off by default; the row every
  game of this fork has, `game/mods/cheats`), the view leaves Link and flies: the left stick along the view and to the
  side, R and L (or Page Up and Page Down) up and down, Ctrl faster (30 m/s against 8), the right stick and the mouse
  turn (the mouse at 0.08 degrees a count, with Mouse camera Native; with As the stick it turns as the right stick).
  nn_hid.c already hands the sticks and R / L to the free camera and keeps them from the game while the row is on.
  `totk.freeCamera` writes the camera component's one-shot eye and target overrides (+0x180, +0x198) and levels its up
  offset (+0x200), picking the components that share the player camera's pose as TotK Recomp's `freecam.c`; the up
  offset is put back when the row goes off and the game camera takes over at once. TotK Recomp's third stage (lock: the
  view held, the game given its input back) is not offered. For a run: `LONGSHOT_SET=system/cheats:debug_tools=1,system/cheats:free_camera=1`.
- `HOS_TOTK_CAMERA_TRACE=1` logs each turn (`camera trace: scope yaw ... turned ...`) and the free camera's pose when it
  moves (`camera trace: free camera at (...) yaw ... pitch ... degrees`).

## The sites

All TotK-only rows (`builds.6fc84352`) in `game/sites/sites.toml`, block `fix/cameras` after `totk.handInput`, `at =
"after"` the load (the free camera `before`), `shape = "data"`, worker thread, engine C callbacks in
`host/totk_camera.c`. Found by byte search of the 1.4.3 words around each TotK Recomp site in the Switch 2 main (most
identical, functions +4 or +8 for a `pacibsp` and moved code); where the words differed, by comparing the two functions'
disassembly side by side (scope stick y in s10 not s11; shield surfing's and the wakeboard's yaw in s10 and their pitch
turn at `[sp + 0x14]` not `0x10`; the waterfall's stick in s12 and its yaw at `[sp + 0x2c]` not `[x29 - 0x34]`).

| Camera | Switch 2 function | Sites (offset: register) | 1.4.3 |
|---|---|---|---|
| AimingTelescope | `f_82490c48` | scopeStickX +0x168 s0, scopeStickY +0x174 s10 (LIMIT_160), scopePitch +0x258 s0, scopeYaw +0x5d4 s1 | 23c0a10, 23c0a1c, 23c0b00, 23c0e80 |
| Horse | `f_8249b9cc`, `f_8249bb94` | horseStickX +0xa4 s8, horseYaw +0xd0 s1; horseStickY +0x64 s8, horsePitch +0x90 s1 | 23cb274, 23cb2a0, 23cb3f8, 23cb424 |
| Lock-on | `f_824a7c6c` | lockOnStickX +0x45c s1, lockOnYawTurn +0x47c s0, lockOnYaw +0x48c s9, lockOnStickY +0x860 s1, lockOnPitchTurn +0x880 s0, lockOnPitch +0x890 s10 | 23d7594, 23d75b4, 23d75c4, 23d7998, 23d79b8, 23d79c8 |
| Bow locked on | `f_8249f594` | bowLockOnStickY +0x44 s9, bowLockOnPitch +0x88 s1, bowLockOnStickX +0x9c s9, bowLockOnYaw +0xdc s1 | 23cecb4, 23cecf8, 23ced0c, 23ced4c |
| Shield surfing | `f_824a0a24` | shieldStickX +0x7c s1 (EPSILON), shieldStickY +0x80 s0 (KEEP_STICK), shieldPitch +0x228 s0, shieldPitchTurn +0x9d4 s0 (share), shieldYaw +0x81c s10 | 23d0100, 23d0104, 23d02ac, 23d0a34, 23d087c |
| Wakeboard | `f_824ab23c` | wakeboardStickX +0x7c, wakeboardStickY +0x80, wakeboardPitch +0x22c, wakeboardPitchTurn +0x280, wakeboardYaw +0x8ec s10 | 23da694, 23da698, 23da840, 23da894, 23daed8 |
| Climbing (Tail) | `f_824a53d8` | tailStickX +0x1c8 s12, tailStickY +0x1d0 s13, tailYaw +0x5fc s0, tailPitch +0x6f4 s1 | 23d4b14, 23d4b1c, 23d4f34, 23d5028 |
| Climbing an object | `f_82493f18` | climbStickY +0x2d0 s1, climbPitch +0x2dc s1 (after the pre-indexed `ldr s1, [x22, #0x88]!`: s1 alone changes, so TotK Recomp's `mov` rewrite is not needed), climbStickX +0x33c s1, climbYaw +0x344 s1 | 23c3d64, 23c3d70, 23c3dd0, 23c3dd8 |
| Waterfall | `f_824adaa4` | waterfallStickX +0xd8 s12, waterfallYaw +0x278 w8 | 23dced8, 23dd070 |
| Dialogue | `f_8249589c`, `f_82499730` | talkStickY +0x114 s11, talkPitch +0x154, talkStickX +0x1bc (EPSILON), talkYaw +0x240; talkManualStickY +0xb4 s9, talkManualPitch +0xe0, talkManualStickX +0x148, talkManualYaw +0x178 | 23c542c, 23c546c, 23c54d4, 23c5554; 23c90ac, 23c90d8, 23c9140, 23c9170 |
| Free camera | `f_80700120` | freeCamera +0x274, before `ldr x8, [x19, #0x18]` | 6286d4 |

Shield surfing's and the wakeboard's stick sites share a signature further on in their functions (their first 0x90
bytes are the same template), as `totk.abilityStickY` shares `totk.abilityStickX`'s.

## Tests

- `tests/test_totk_camera.py`: every fix/cameras site has its row (callback, build entry, signature), owner row,
  engine binding, host-sys declarations, `game_host.h` prototype and callback; through the callbacks on fake cameras:
  the scope's pad share, degrees and its pitch limit (the share past it kept in the stick), the horse, lock-on's double
  turn load taken once, shield surfing's epsilon stick, kept stick and its pitch turn cut to the pad's share, the
  waterfall's W load (upper half cleared), a dialogue step without the mouse unchanged; the free camera off, its start
  at the game's pose, 8 m/s forward and R up by the wall clock, the mouse turning it (and not the game's stick) and the
  up offset put back when it goes off. The fix/camera checks still pass on the table-driven loads.
- `cargo test -p sites` passes.

## Runs

The worktree's `profile-totk` / `profile-totkb` from the pristine test save (`-Pristine`), fast Continue to Lookout
Landing (`-FastUntil 1250`, script `21:A,...,31.5:A`), `HOS_INPUT_DEVICES=script`, `HOS_TOTK_CAMERA_TRACE=1`, Mouse
camera Native (the default). No FATAL in any run.

| Run | Input | What it showed |
|---|---|---|
| cams-1, 160 s | `45:RS`, `48:MX=10/1000`, `50:MY=-10/1000`, `53:B`, `60:ZL/6000`, `61:MX=10/1500`, `63.5:MY=10/1000` | **The Scope turns by the mouse in degrees**: the RS click opened the Scope (shot 3000: the Scope's frame, "Place pin / Quit"), traced as the aiming camera: `aiming (bow, throw) yaw -93.994 before, turned -0.800`, then -1.600 a step (20 counts, 0.08 a count) for 61 steps, each step's yaw the last one's after. ZL with no enemy near is the free orbit's recentre, not lock-on: the orbit took the mouse (`orbit yaw 170.154 ... turned -0.800`, 90 steps) |
| cams-2, 160 s | Free camera on from the start (`LONGSHOT_SET=system/cheats:debug_tools=1,system/cheats:free_camera=1`), `45:LUP/2000`, `48:MX=10/1000`, `50:R/1000`, `52:MY=10/1000`, `55:LUP/1500` | It anchored on the title scene's camera component (`starting at (18.9 2.8 4.9)`) and kept that pose when the load reused the component: the world drawn from near its origin (shot 2640). Fixed: a jump of the game's eye over 50 m starts the flight again (9cc0721b1) |
| cams-4, 150 s | the same, on the fix | **The free camera flies**: it starts again at the world's camera (`starting at (-293.4 132.6 -139.7)`), the left stick 2 s forward moved it 16 m along its yaw 40.8 (8 m/s), the mouse turned it to yaw -55.2 (1200 counts, -96 degrees), R 1 s raised it 8 m (132.57 -> 140.57), the mouse down took the pitch to its -85 limit. Shots: 2640 Link at the tower, 2880 the view away from Link over the plaza, 3240 straight down on the ground and a stair from above |
| cams-3, 160 s | `45:ZR/7000`, `47:RS` (the bow's zoom), mouse, `57:LUP/6000` with X jumps, mouse | ZR + RS stays the aiming camera (yaw and pitch, 61 steps each, `pitch 12.306 before, turned -0.800`); walking off the tower's platform reached no climbable wall: only the orbit's traces after |

Not reached from the test save at Lookout Landing (no horse, no enemy, no wall, shield surf or wakeboard in reach,
no dialogue camera with the mouse moving): the horse, lock-on, the locked-on bow, shield surfing, the wakeboard, the
three climbing cameras and the dialogue cameras are placed (the build's `gen/edits.txt` lists all 47 sites, `lift: 134
hook sites placed`) and unit-tested, not seen in a run.

## What is left

- **Hand checks** (the runs could not reach them): on a horse, the camera turns with the mouse, 0.08 degrees a count, and
  its pitch stops at the horse camera's limits; ZL on an enemy, the mouse moves the view off the target and it returns
  when the mouse rests; the bow drawn while locked on; shield surfing down a slope and the wakeboard (the pitch by
  the mouse, the board steering by the stick as before); climbing a wall, an object and a waterfall (the waterfall's
  up and down stays the stick's: it moves the camera's height); turning the camera in a conversation that allows it.
  Each logs `mouse: TotK's <camera> camera angles directly` once, and with `HOS_TOTK_CAMERA_TRACE=1` each step.
- **Which camera `f_82490c48` is** (TotK Recomp's AimingTelescope): not the Scope and not the bow's zoom here. Its
  sites are harmless while it does not run; a run that reaches it shows `scope ... turned` in the trace.
- **The free camera**: no lock stage (TotK Recomp's off -> move -> lock) and no key of its own: it is the Debug tab's
  row. Link stands still while it flies (nn_hid.c keeps the sticks from the game), as the row does in every game.
- The three watch-only loads of TotK Recomp (lock-on's input test, the waterfall's height, HorseLockOnEmpty) keep the
  mouse as a stick share.
