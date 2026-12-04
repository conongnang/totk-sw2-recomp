# Branch fix/camera: TotK's direct mouse camera and aiming

What this branch changed, each site, the runs and what they showed, and what is left. Written 2026-12-04.

## What changed

With the Insert menu's **Mouse camera** on **Native** (the default), the captured mouse no longer stands in for the
right stick in TotK: it turns TotK's own camera angles, 0.08 degrees a count at sensitivity 1, with no dead zone, no
response curve, no acceleration and no smoothing. As the stick keeps the mouse panning of fix/input (the stick path,
with the game's curve). `host/totk_camera.c` holds it all; it is TotK Recomp's patch set `mouse_direct`
(`runtime/mouse_direct.c`, MIT, provenance in `host/PROVENANCE.md`) rewritten for the Switch 2 build's sites.

- **Where the mouse enters.** TotK's camera controller has one input update (`f_808fd6c4`) that turns the stick into a
  radial dead zone, clamps it to the unit circle, applies StickExponent and stores it at the input object's
  `+0x420`/`+0x424`. The mouse is added just before that store, after all three, as a linear stick share divided by the
  frame ratio, so every camera that turns by the stick turns by the mouse in proportion to its counts. The same site
  takes the step's sample: the pad's own processed stick and the mouse's turn in degrees.
- **The free orbit** (the field camera, `f_803551d8`) squares its vertical input and filters its speed. Its entry takes
  the mouse's share back out of the stored stick, and at its final spherical angles the mouse's degrees are added; its
  persistent pitch (`+0x108`, less its vertical offset `(1 - +0x88) * +0x10c`) and yaw (`+0x120`) move with them, and
  the pitch the mouse chose is held against the follow's easing until a pad's vertical input, a lock-on or an
  override (`input +0x148` bit 5, `+0x15c` bit 6) takes it back.
- **The aiming camera** (bow and throwing), **the Purah Pad camera** and **the ability camera** (Ultrahand, Fuse,
  Ascend, Recall, Autobuild) each turn by the stick times their speeds (the aiming camera's through a curve) added to a
  base angle: the stick's load gets the pad's part only, the base angle's load the mouse's degrees, once a sample. The
  ability camera's offset mode (Recall's cursor) keeps the mouse as its stick; past its pitch limits the mouse's share
  past the limit stays in the stick, which there moves the camera's distance (as on Switch 1).
- **Sensitivity and inversion**: the menu's Mouse sensitivity (and `-`/`=`, which `nn_hid.c` still reads in the Native
  path) multiplies the 0.08; Invert mouse horizontal and vertical turn the mouse around; the game's own camera inversion
  (the input update's flags, bits 1 and 2) is undone for the mouse, so it turns the stick only.
- **When the mouse is the camera's**: `nn_hid.c` leaves the motion to the camera input site while that update ran in
  the last 150 ms and took input (its flags' bit 0 clear) and the ability wheel is closed (L, Q on the keyboard).
  Otherwise (a menu, a cutscene, the wheel, a build that does not place the sites) the mouse is the right stick, as
  As the stick has it. fix/input's fallback (Native as the stick in TotK, logged once) is gone; a TotK build whose
  tables place no camera site still falls back and logs `hid: Mouse camera Native: this TotK build places no camera
  site ...`.
- `HOS_TOTK_CAMERA_TRACE=1` logs each mouse step: the counts the input update took, and each camera's angle before and
  the degrees added (`camera trace: ...`).

## The sites

All are TotK-only rows (`builds.6fc84352` alone) in `game/sites/sites.toml`, in a block of their own headed
`fix/camera`, each an engine C callback (`hos_site_totk_*`, `host/totk_camera.c`) on a worker thread, `shape = "data"`
(they change registers and the camera's own fields, never a branch). Switch 1 1.4.3 counterparts are TotK Recomp's
`recomp/patches-v143.txt` set `mouse_direct`.

| Site | Switch 2 (6fc84352) | What it does | Switch 1 1.4.3 |
|---|---|---|---|
| `totk.cameraInput` | `f_808fd6c4+0x9c`, before `str s9, [x20, #0x420]` | the mouse's linear share into s9/s10 (x, y) after dead zone, clamp, exponent; the sample | `main+0x874cb4` in `main+0x874c1c` |
| `totk.cameraActivity` | `f_808fd6c4+0x164`, before `ldp d9, d8` ahead of the last `str w8, [x20, #0x418]` | a mouse step is input: `w8 = (w8 \| 0x11) & ~0x28` | `main+0x874d7c` |
| `totk.orbitBegin` | `f_803551d8` entry (x0 the orbit, `ldr x8, [x0, #8]` after the prologue) | the mouse's share out of `input +0x420/+0x424`; the held pitch's bookkeeping | `main+0x18e444` |
| `totk.orbitAngles` | `f_803551d8+0xd1c`, before `ldr s12, [sp, #0x34]` | degrees into the final pitch `sp+0x34` and yaw `sp+0x38`, `+0x108`, `+0x120` | `main+0x18f108` (`sp+0x44/0x48`) |
| `totk.aimStickY` | `f_8248eca0+0x218`, after `ldr s1, [x22, #0x424]` | the pad's y | `main+0x23beb94` |
| `totk.aimPitch` | `f_8248eca0+0x258`, after `ldr s1, [x19, #0x15c]` | the pitch target + degrees | `main+0x23bebc8` |
| `totk.aimStickX` | `f_8248eca0+0x4b8`, after `ldr s1, [x22, #0x420]` | the pad's x | `main+0x23bee2c` |
| `totk.aimYaw` | `f_8248eca0+0x584`, after `ldur s1, [x29, #-0x48]` | the yaw + degrees | `main+0x23beeec` |
| `totk.finderStickY` | `f_82492adc+0x1c8`, after `ldr s11, [x21, #0x424]` | the pad's y | `main+0x23c2890` |
| `totk.finderPitch` | `f_82492adc+0x1ec`, after `ldr s1, [x19, #0x50]` | the pitch + degrees | `main+0x23c28b4` |
| `totk.finderStickX` | `f_82492adc+0x26c`, after `ldr s11, [x21, #0x420]` | the pad's x | `main+0x23c2934` |
| `totk.finderYaw` | `f_82492adc+0x298`, after `ldr s1, [sp, #0x48]` | the yaw + degrees | `main+0x23c2964` (`[sp, #0x48]`) |
| `totk.abilityStickX` | `f_824a3770+0x1b0`, after `ldr s8, [x23, #0x420]` | the pad's x (offset mode: the game's) | `main+0x23d2eec` |
| `totk.abilityStickY` | `f_824a3770+0x1b8`, after `ldr s14, [x23, #0x424]` | the pad's y, plus the mouse past the pitch limits | `main+0x23d2ef4` |
| `totk.abilityPitch` | `f_824a3770+0x40c`, after `ldr s0, [x19, #0x160]` | the pitch + degrees, before its clamp | `main+0x23d3158` |
| `totk.abilityYaw` | `f_824a3770+0x784`, after `ldur s1, [x29, #-0x50]` | the yaw + degrees | `main+0x23d34cc` |

How they were found, with no Switch 1 disassembly (no tool here decrypts the Switch 1 NSPs): the input object's
processed stick is the only pair of stores `str s, [x, #0x420]` / `#0x424` with the dead-zone and exponent code before
it; the camera modes' functions are the cluster of `ldr s, [x, #0x420/#0x424]` loads at `0x8248eca0..0x824adaa4`, in
the same order and with nearly the same offsets as Switch 1's `0x23be978..0x23dce00` (Aiming's loads at `+0x218`,
`+0x4b8` against `+0x21c`, `+0x4b4`); the free orbit is the function that starts `ldr x8, [x0, #8]; ...; ldr x26, [x0,
#0x20]`, reads `input +0x420/+0x424`, `+0x148`, `+0x15c` and its own `+0x88`, `+0xf8/+0xfc`, `+0x108`, `+0x10c`,
`+0x120`, clamps the final pitch to +-89.9 into `sp+0x34` and loads it back into s12 for the eye. The free orbit's
state moved from Switch 1's `+0x188` checks to `+0x180` here.

## Runs

`profile-totk`, the pristine test save, Continue (`22:A,26:A,30:A`, Yamiyo Shrine), `HOS_INPUT_FRAME_CLOCK=1`,
`HOS_TOTK_CAMERA_TRACE=1`, Mouse camera at its default (Native).

| Run | Input | What it showed |
|---|---|---|
| camera-1, 110 s | `55:MX=5/1000, 60:MX=40/1000, 65:MX=-20+MY=10/1000` (the later bow presses came after the run's end) | **proportional, no acceleration**: 10 counts a step turned the free orbit -0.800 degrees on each of 59 steps, 80 counts -6.400 on each of 59, (-40, 20) gave +3.200 yaw and +1.600 pitch: 0.08 degrees a count at every size. Each step's yaw before is the last step's after (the game keeps the angle). Shots 3240 -> 3360 -> 3900: the view swings round the shrine's hall; mouse down tilts the view down to a top view of Link at 4020 (pitch held at the orbit's 89) |
| camera-2, 120 s | `45:MX=5/500`, `48:KEY_X/7000` (X is ZR: the bow drawn), `50:MX=10/1000`, `52:MY=-10/1000`, `56:KEY_MINUS`, `58:MX=10/500`, `60:MX=-40/500` | **the bow follows the mouse directly**: with the bow drawn the aiming camera's sites took every step, 20 counts -> -1.600 yaw (59 steps), -20 counts up -> -1.600 pitch (59 steps), each step's angle before the last one's after. **Sensitivity**: after `-` (1.00 -> 0.80) 20 counts -> -1.280 and -80 -> +5.120, 0.064 a count. Shots 2940 -> 3060: the drawn bow's view swings from the hall's arch to the pillar; 3180: mouse up, the view up at the ceiling |
| camera-3, killed at the pause (log kept) | `45:KEY_Q/150` (L, meant to enter the ability camera), then motion | the 150 ms L tap did not bring up the ability camera (only the free orbit's traces, at 0.064 a count: the `-` of camera-2 is kept in the profile's settings, as the key is meant to; put back to 100 by hand after). The ability camera's sites are placed and unit-tested but **not seen in a run** |
| camera-4, 95 s | `HOS_MOUSE_NATIVE=0` (As the stick), `44:MX=10/1000`, `48:KEY_X/5000`, `50:MX=10/1000` | **the stick path is unchanged with Native off**: no `camera trace` line (no direct site took the mouse), and the camera still turns by the mouse as the right stick (shots 2640 -> 2760: from the hall's arch round to the pillar and the gate) |

## What is left

- **Ultrahand's held object** (TotK Recomp's `hand_input`, 1.4.3 `main+0x1d59460`, after the manipulation
  controller's power curves) and **the mouse shake that detaches a fused part** (`mouse_shake_step`) are not ported:
  while Ultrahand holds an object the mouse turns the camera (the ability camera's sites), not the object's own input.
- **The other cameras of TotK Recomp's list** (scope, horse, lock-on, the bow while locked on, climbing, the waterfall,
  shield surfing, the wakeboard, the dialogue cameras) get the mouse as a linear stick share through
  `totk.cameraInput`: proportional and without the dead zone or the exponent, but at each camera's own stick speed, not
  0.08 degrees a count. Their functions are found (the `0x8248eca0..0x824adaa4` cluster, `docs` above); the scope's code
  differs from Switch 1's around its pitch limit and needs a closer read.
- **The orbit's distance-state fix** (TotK Recomp's `orbit_state`, 1.4.3 `main+0x18ea34`: keeps the automatic-distance
  state 3 when entering the manual state 4 during an aim return, so a close-up radius is not latched) is not ported:
  the state's checks moved (`+0x180`/`+0x188`, `0x803557d4..0x80355844`). Watch for a camera that stays close after
  aiming with the mouse.
- **The bow-drawn sensitivity scale** (TotK Recomp's `mouse_aim_scale`) is not offered: the bow turns at the same 0.08.
- **Camera speed** (TotK Recomp's `camera_speed.c`, `TOTK_STICK_SENS`) multiplies the stick's turn rates by editing
  `PlayerCamera.game__component__PlayerCameraParam.bgyml` inside `Pack/Actor/PlayerCamera.pack.zs` (a SARC, zstd with the
  pack dictionary) as the RomFS serves it. Not ported: it needs a RomFS rewrite path the host does not have for packs,
  and the Switch 2 Edition's own options keep their five camera speeds (StickSensitivity 0.8 to 2.4). The mouse does
  not depend on it.
- **Gyro**: the six-axis state (`host/hos_motion.h`, Eden's filter) was reviewed against TotK Recomp's
  `motion_fusion.c`: both hand out acceleration in G, angular velocity in turns a second, the summed rotation and the
  direction as the pad's axes in a frame whose z is up, the orientation pulled toward gravity (Mahony). Longshot's is
  Eden's, the reference the game aims right with; TotK Recomp's adds a stronger pull while still and a calibrate row,
  not needed with Eden's learned bias. `tests/motion_test.c` now also checks that the direction turns the way the
  angular velocity and the rotation say (a quarter turn about +z takes the pad's x to +y; nose up tilts its y toward
  +z). No controller here, so no run.
