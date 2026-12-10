# Branch fix/handmouse: Ultrahand's held object follows the mouse in Native (issue #7)

Written 2026-12-10.

## The report

GitHub issue #7: with the Insert menu's Mouse camera on Native, an object held with Ultrahand cannot be raised or
lowered with the mouse. The keyboard, a pad's right stick and the As the stick mouse mode all move it.

## Cause

Confirmed in the code. In Native, `host/totk_camera.c` takes the mouse only at TotK's camera input update
(`totk.cameraInput`) and the cameras' angle sites, and `nn_hid.c` leaves the mouse's motion to those sites instead of
putting it on the right stick. Ultrahand's held object does not move by the camera's processed stick: its manipulation
controller reads the player's own input (its fields `+0x11c`/`+0x120`) and runs it through per-axis power curves. So in
Native that controller never saw the mouse; only the ability camera turned. This was the first item of
branch-camera.md's "What is left" (TotK Recomp's `hand_input` and `mouse_shake_step`, not ported).

## The fix

TotK Recomp's `hand_input` and mouse shake (`runtime/mouse_direct.c`, MIT), ported to the Switch 2 build:

- **`totk.handInput`** (new site, TotK-only, `builds.6fc84352`): `f_81dfb9b0+0x5e4`, before `str w8, [sp, #0x48]`,
  after the controller's two signed `powf` curves. x is at `[sp + 0x60]`, y in `s15`, the controller in `x19`: the
  same registers and offsets as 1.4.3. The callback adds the mouse's share of the latest camera input sample, once a
  sample (generation and controller), and only while the sample is fresh (150 ms).
- **The share** (`hos_totk_mouse_hand`, pure): `HAND_PER_COUNT` 0.03 a count vertically and twice that (`HAND_X_GAIN`)
  sideways, times the Mouse sensitivity over the frame ratio, at most `HAND_MAX` 3 full tilts a step; mouse up raises
  (y = -dy). TotK Recomp's 0.01 was too slow in the user's check; the rates are the user's. `HOS_TOTK_HAND_SCALE`
  (both axes) and `HOS_TOTK_HAND_SCALE_X` (sideways) multiply them, 0.1-10. The menu's Invert mouse rows turn
  it around, and the game's inversion flags (the camera input's bits 1, 2) too, as TotK Recomp's `camera_input` does.
- **While the controller runs** (`hand_active`: it ran in the last 150 ms) the camera input takes the mouse even when the
  camera blocks input, without adding it to the camera's stick then, and `hos_totk_mouse_native` keeps the motion for
  the camera sites instead of falling back to the right stick. When the camera accepts input it still turns with the
  mouse as before (the ability camera's sites), as in TotK Recomp.
- **The mouse shake** (`hos_totk_shake_step`, TotK Recomp's `mouse_shake_step`): while the controller runs, horizontal
  swings of at least 10 degrees of camera turn that reverse twice within 350 ms make the right stick follow, full tilt
  to each side, each side held at least 66 ms, neutral when the mouse rests, over after 150 ms without motion.
  `nn_hid.c` puts the side on the right stick's x (TotK Recomp's `input.c`); while it swings the camera's stick loads
  take the pad's x as 0, since the mouse's own turn is already in degrees.

## How the site was found

TotK Recomp names the 1.4.3 site `main+0x1d59460` (`site mouse_direct main 1d59460 b9004be8 ...`). The Switch 1 1.4.3
main extracted by fix/dynres (`work\s1\main143.bin` in the main checkout, never in git) was disassembled there: the
function starts at `main+0x1d58e80`, and the site follows the y curve `fcsel s15, s0, s1, ge` and four `ldrb` of
`x19 + 0x13e..0x141`. The sequence `ldrb w8, [x19, #0x13e]; ldrb w11, [x19, #0x13f]` occurs once in the Switch 2 main,
at `0x81dfbf80`; the code around it is the same instruction for instruction (the curves of `+0x11c` and `+0x120`, `str
s0, [sp, #0x60]`, `fcsel s15`). The function is `f_81dfb9b0` (from the build's `gen\functions.txt`; it starts with
`pacibsp`, so its offsets are 4 more than 1.4.3's). The row's signature is the six words at `+0x5d0`, with a guard on
`str s0, [sp, #0x60]` at `+0x5b0`.

| Site | Switch 2 (6fc84352) | Switch 1 1.4.3 |
|---|---|---|
| `totk.handInput` | `f_81dfb9b0+0x5e4` = `0x81dfbf94`, before `str w8, [sp, #0x48]` | `main+0x1d59460` in `main+0x1d58e80` |

## Tests

`tests/test_totk_camera.py` (game-free) now also checks the share's rate, clamp and inversions; that with the controller
running a step with the camera blocked takes the mouse but leaves the camera's stick, that the held object's x and y get
the share once a sample and not from a stale sample, that the mouse goes back to the right stick 150 ms after the
controller stops; the shake's follow, side hold, rest and end, that short swings and slow turns do not shake; and that a
shake through the camera input puts a side on the stick with the ability camera's stick load taking the pad's x as 0.

## Runs

Built in the worktree (builder and game): `lift: 83 hook sites placed` (main 82), and the build's `gen\edits.txt`
has `81dfb9b0 ... site: totk.handInput`. Runs from the test save copied into the worktree's `work\profile-totk`
(`-Pristine`), fast Continue into Lookout Landing, `HOS_INPUT_DEVICES=script`, `HOS_TOTK_CAMERA_TRACE=1`, Mouse camera
Native (the default); Ultrahand chosen with `L/2500` and `RRIGHT/1500` at 80 s.

| Run | Input | What it showed |
|---|---|---|
| hm1, 150 s | Ultrahand, `MY=6/1500`, A, `MY=-15`, `MY=15`, a shake | Ultrahand came up (the green hand, "A Grab"). The mouse turned the ability camera (`ability pitch ... turned +0.960` per step) down to a top view. Nothing was under the crosshair, so A grabbed nothing. No `held object` line and no `Ultrahand holds`: **the manipulation controller does not run while nothing is held**, so `hand_active` does not take the mouse away in plain Ultrahand aiming |
| hm2, 165 s | Ultrahand, a slow pitch sweep (`MY=1/8000`) and a yaw sweep (`MX=2/8000`), a shot every 20 presents | The aim follows the mouse smoothly at 0.08 degrees a count. None of the platform, stairs or lamp posts around Lookout's tower was highlighted as grabbable |
| hm3, 160 s | the inventory (`PLUS`, `DOWN` x3, `RIGHT` x2, A, `DOWN`, A, `PLUS`) to drop a weapon, a step back, Ultrahand, a pitch sweep | No grab either (no `held object` line) |

No FATAL in any run.

## What is left

- **The user's check (2026-12-10)**: with an object held, the mouse raises, lowers and swings it; at 0.01 a count it was
  too slow, at 0.03 vertically good and sideways still slow, at 0.06 sideways good. The shake that detaches a fused part
  was not checked: with `HOS_TOTK_CAMERA_TRACE=1` the log shows `mouse: a shake while Ultrahand holds an object swings
  the right stick with it` when it fires.
- While an object is held and the camera accepts input, the mouse turns the ability camera **and** moves the object, as
  TotK Recomp has it (a pad's right stick feeds both too). If that turns out to double the vertical motion in play, the
  ability camera's sites could leave the mouse out while `hand_active`.
- A save in front of a grabbable object (or a recipe for the inventory's Drop that is known to work) would make the
  check a one-line script.
