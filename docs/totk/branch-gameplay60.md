# fix/gameplay60: the Tenbez Shrine launchers above 60, the free camera's distance after aiming with the mouse

Two gameplay gaps of [recomp-audit.md](recomp-audit.md) (ranks 8 and 9), ported from TotK Recomp.

## 1. The Tenbez Shrine launchers above 60 (`totk.shutterSpeed`, P041, H018)

TotK Recomp's set `shutter` (1.4.3 `main+0x25e55d0`, commits c4928ff and 02220fc): the shrine's two ball launchers carry
`SpeedForOunce = 1.01` and `shouldUseOunceSpeed`, read by the AINB node `QueryBlackboardGetF32FromActorForOunce`. The
Switch 1 build of the node ignores the pair; TotK Recomp multiplies the value by `1 + 0.065 (1 - r)^2` (r the time
object's 30 Hz ratio, clamped to 0..1), its fit for an apex of 6.2-6.35 from 45 to 144 fps.

**The Switch 2 counterpart** (branch-realtime2.md had not found it): the 1.4.3 function's float load
(`ldr w8, [x20, #0x120]; cmp; b.le; ldr x8, [x20, #0x128]; cbz; ldr s0, [x8, w0, uxtw #2]`) is in 20 functions of each
build in the same order; the 1.4.3 node's neighbours `0x25e53c0`/`0x25e55bc`/`0x25e580c` are the Switch 2's
`0x826cce58`/`0x826cd088`/`0x826cd304`, but the middle one is 0x34 bytes longer: **`f_826cd03c`**, the evaluation that
tests its input `shouldUseOunceKey` (`ldr x8, [x19, #0x58]; ldrb w8, [x8]; cbz`) and then reads the key at `+0x40`
instead of the base key at `+0x20`. Its setup `f_826cd0c8` binds `+0x48` to `BlackboardKeyForOunce` and `+0x58` to
`shouldUseOunceKey` (strings at `0x82db2a1b`, `0x82d917f0`). So the Switch 2 Edition reads the 60 fps tuning itself,
and is right at 60.

**The fix**: a C callback after the value's load (`f_826cd03c+0x60`, `host/totk_frame.c` `hos_site_totk_shutter`): with
the flag set and the real-time step's frame under one vsync, the value times `fit(r) / fit(0.5)`, r the frame's 30 Hz
ratio (the step's vsyncs / 2): the launch TotK Recomp's fit gives at that frame rate over the one it gives at 60. 1.0200
at 120, 1.0124 at 90, 1.0330 at 240; at 60 and slower, with the step off or the flag clear (every other user of the node)
the game's value bit for bit. `HOS_TOTK_SHUTTER=0` turns it off. The first launcher read is logged once (`totk: a Tenbez
launcher read its 60 fps speed ...`).

Test: `tests/test_totk_shutter.py`.

## 2. The free camera's distance after aiming with the mouse (`totk.orbitState`, P018)

TotK Recomp's `orbit_state` (1.4.3 `main+0x18ea34`, `runtime/mouse_direct.c`): the free orbit's manual state 4
integrates its pitch and distance from the stick; the direct mouse bypasses those integrators, so entering 4 as the
camera eases back from aiming latched the close-up's distance. branch-camera.md said the state checks had moved; they
have not: **the code at `f_803551d8+0x5f4..+0x650` (`0x803557cc..`) is 1.4.3's `0x18ea00..` instruction for
instruction**, `+0x180` the state, `+0x188` a request, `+0x184` the last state. The site is `before` the
`ldr w8, [x20, #0x188]` at `+0x628` (`0x80355800`), every way to the store of the chosen state (w10 to `+0x180`).

**The fix** (`host/totk_camera.c` `hos_site_totk_orbit_state`): state 4 becomes the automatic 3 while the mouse holds the
orbit's pitch (its track's input is this orbit's and `hold_pitch`), the camera input step is fresh (150 ms) and took
input, the pad's processed stick is 0, ZR and R are up (`hos_totk_aim_buttons`, from `nn_hid.c`), no lock-on (input
`+0x148` bit 5) or override (`+0x15c` bit 6) and `+0x188` is 0. Only with Mouse camera Native.
`HOS_TOTK_ORBIT_STATE=0` turns it off (for a comparison on one build). Logged once (`mouse: TotK's free camera keeps its
automatic distance ...`), and each time with `HOS_TOTK_CAMERA_TRACE=1`.

Test: the orbit-state cases in `tests/test_totk_camera.py` (4 -> 3 only then; other states, a request, ZR, lock-on,
override, the pad's stick, a stale step, a blocked camera, an orbit the mouse no longer holds, Native off: unchanged).

## Runs

Built in the worktree: `lift: 87 hook sites placed`; `gen\edits.txt` has `826cd03c ... site: totk.shutterSpeed` and
`803551d8 ... site: totk.orbitBegin; site: totk.orbitAngles; site: totk.orbitState`. (A first signature, the float load
alone, matched 20 functions and stopped the build; the signature is now the node's flag test and Ounce key load, found
once, the load a guard.) Runs from the test save (`-Pristine`), fast Continue into Lookout Landing,
`HOS_INPUT_DEVICES=script`, `HOS_TOTK_CAMERA_TRACE=1`, Mouse camera Native (the default); B runs have
`HOS_TOTK_ORBIT_STATE=0` (the game's state) on the same build, in `profile-totkb` (the same pristine save).

| Run | Input | What it showed |
|---|---|---|
| gp60-camA / camB, cap 60 | `45:ZR/6000`, mouse while aiming, release at 51, mouse after | The bow drawn, the aiming camera turned by the mouse (271 yaw, 61 pitch steps). After the release Link stays in the bow's stance (the crosshair, 998 arrows) until he moves, so the free orbit never ran again: no state line. camB was a cold shader start (the build was `-NoPrepare`) and never reached the world |
| gp60-camA2 / camB2, cap 60 | the same with `ZR/3000`, `B` at 49, a step, mouse at 51.5 | The bow put away, the free orbit turned by the mouse (212 steps). No state 4 chosen (no state line); the shots at 3900 are the same in A and B: the camera at its normal distance behind Link |
| gp60-camA3 / camB3, cap 60 | `ZR/3000`, then at 49 `LUP/1500` with the mouse moving (`MX=8/2500`) while the camera eases back | **A: `orbit state 4 -> 3 (the mouse holds the pitch)` once**, as Link walked off with the mouse moving: the site is reached and chooses the automatic state. B (the game's 4): the shots at 3300 and 4080 are nearly the same as A's, the camera at its normal distance in both: Link was inside Lookout Landing's tower, where the camera's collision holds it close anyway, so the latched close-up was not seen |
| gp60-cam120, `HOS_FPS_MAX=120` | wall-clock Continue, the same aim and walk at 100 s | The world at 66-79 fps (cap 120; other agents' games on the GPU), speed 1.000; aiming and the free orbit by the mouse (575 trace steps), no state line this time, no FATAL. No launcher line (no Tenbez Shrine near the save) |

No FATAL in any run. The launcher's site was not reached in any run (no `totk: a Tenbez launcher` line): the test save is
nowhere near the shrine.

## What is left

- **Tenbez Shrine at 90-120 fps by hand**: the site is placed and unit-tested but not reached. Check: at
  `HOS_FPS_MAX=120` the log's `totk: a Tenbez launcher read its 60 fps speed (SpeedForOunce) 1.0100, the frame 0.500
  vsyncs: x1.0200` on the first launch, and the ball landing in the receiving launcher's seat, not on its rim, at 120
  and at 60; `HOS_TOTK_SHUTTER=0` for the game's own at 120 (short). If the fit over-shoots at 120 on the Switch 2's
  physics, the scale is one constant in `hos_site_totk_shutter`.
- **The camera's distance after aiming by hand, in the open**: the state switch is seen (gp60-camA3) but the latched
  close-up of the game's state 4 was not reproduced in the tower. Check in open ground: draw the bow (right mouse or
  ZR), turn with the mouse, release, walk off while moving the mouse; the camera should pull back to its usual distance;
  with `HOS_TOTK_ORBIT_STATE=0` it may stay close.
