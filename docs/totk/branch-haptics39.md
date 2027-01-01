# fix/haptics39: a DualSense's triggers for the bow and the shield (issue 39)

GitHub issue 39 asks for RenHDrum's "HD Haptics+" in TotK. The kicks on L2 and R2 from the vibration were in the game
already (**DualSense HD Haptics**, on by default). New is what depends on what Link does.

## What it does

**DualSense triggers: bow and shield** (`totk_dualsense_triggers`, `HOS_TOTK_DUALSENSE_TRIGGERS`), Controls, TotK only, off
by default, shown with HD Haptics on:

| Moment | How it is known | Trigger |
|---|---|---|
| The bow is drawn | verb 58, 59 or 205 in any of Link's five action slots | R2 stiffens with the pull, let go on the shot or the release |
| The shield is raised (2027-01-01) | in play with no bow, before the pull; then verb 57 in the second slot within 250 ms of it | L2 pushes back, 1 of 8 (5 and 3 were too heavy for the maintainer); not at the title screen or in a load (`Title_00`, `LoadingFade_00`; standing still is all verbs 0 too), nor within 500 ms of a menu |
| A blow on the shield | the first slot's verb becomes 160 (0.85, 0.6 before), 151 or 162 (1.0) | L2 one push of 50 ms, 7 or 8 of 8 |
| A menu, the map, a strip, the camera, dialogue, the scope; no Link; the window behind; the Insert menu; Pause in background; the game not reading its pad for 500 ms | the open screens (`host/totk_menu.c`), verbs 52, 53, 88, 89, the pad's reads | both let go, the vibration's kicks too |

A Vibration strength below 100 % softens the bow and the push. If the game crashes or is killed, the builder, which has the
pads, sends both triggers Off (`triggers_after`, `let_go` in `builder/crates/build-core/src/pads.rs`); that also covers the
kicks there were before.

`host/totk_triggers.c` is all of TotK's part. How it is wired: [input.md](../dev/reference/input.md).

## Link's action verbs in the Switch 2 main (6fc84352)

Found by matching the code of the Switch 1 1.4.3 main, whose way to them RenHDrum's patch for TotK Recomp has:

- `[0x83bd8fa0]` is the player's root object (the slot `0x83aceb10` holds that address; read at `0x80d1eedc`, which matches
  Switch 1 `0xc7eec0` instruction for instruction, and at `0x80767834`, Switch 1 `0x7217c4`);
- root `+0x28` the unit, `+0x30` its id (-1 none); unit `+0x40` the actor, `+0x48` the id;
- actor `+0x24` its state (7 to 11 not usable), `+0x228` its components; components `+0x158` the animation's;
- animation `+0x1f0` five slots (`0x8003cba8`); slot `+0x28` the verb, `+0x4c` the one to use where that is `0x11c`.

The numbers are the same in both builds: each has 678 places that compare a verb, with the same count for each number.

## Decided

- **RenHDrum stays at v0.7.1.** It has all that is used here (the bow, the knock, the menu release). The newer versions change
  pads that work now: 0.8.0 the Switch Pro Controller's curve, 0.9.0 an Xbox pad's trigger motors (ten times stronger), a
  DualSense's Bluetooth buffer and speaker report, the Switch 2 Pro's encoding, 0.9.1 the vibration's kicks; upstream says
  that most of it was not tried on the controllers.
- **Zonai devices on a shield have no effect of their own.** Upstream knows them by the names of their sounds, which this port
  does not read. What they make vibrate still kicks in a held L2.
- **Licences**: RenHDrum's patch for TotK Recomp is MIT, its patches for Longshot and Donkey Kong Bananza GPL-3.0-or-later;
  `third_party/renhdrum/PROVENANCE.md` said GPL for the whole folder. `NOTICE.md` and `host/PROVENANCE.md` have the row.

## Checked

- In the game, windowed, no controller, `HOS_INPUT_DEVICES=script`, `HOS_TOTK_TRIGGER_LOG=1` (the bytes a cabled pad would be
  sent), the test save at Lookout Landing, screenshots beside the log:
  - ZR with the bow: verbs `40 59`, R2 `21 f8 03 00 10 8d 35`, Off when ZR is let go, again at the next draw;
  - the pause menu and the map: both Off, and ZR held there sends nothing; the material strip the same;
  - ZL: verb 57, L2 free; a bomb flower's blast on the shield: verb `151`, L2 `21 ff 03 ff ff ff 3f` once, then Off;
  - the row off: no such line in the log, with a bow drawn.
- `tests/test_totk_triggers.py`: the bytes, on RenHDrum's own director, for the draw, the shot, both blows, each way out held
  and shaken, the strength, the row off. Taking each guard out makes it fail.
- `build-core`: both triggers Off when a session ends or the pad goes, on the cable and over Bluetooth.
- `test_key_press_queue.py`, `test_prompt_cache_errors.py` and the doctests of `api` (`cargo test -p api --doc`) fail without
  this branch too.

## On the maintainer's DualSense (2026-12-31, cable)

- **The triggers work**, felt by the maintainer. **No vibration was felt**, and that is the pad's: its voice coils stay still whatever its
  sound card is given. Measured with the pad's own accelerometer, with no game running (`work\issues-1231\i39\`: `tone`, `excl`, `send`, `feel`): a tone of
  160 Hz on channels 3 and 4 at up to 0.8, shared and exclusive, with each of the pad's mute, power and route bits set or cleared, moves
  it 0.0016 g, as at rest. Its motors move it 0.5 g. Windows has the card as it should be (four channels, 48 kHz, full volume, not
  muted). Not tried: the pad plugged in again, another port or cable, another DualSense.
- So on such a pad **Vibration: Basic** is the answer, and the row's triggers work there now (`rh_ds_triggers_motors`): a trigger's block without
  the motors' bits stops the motors, so it carries what they do. The pad itself says so: R2's effect on, and still shaking.
- Not done: finding such a pad by itself. A short buzz and a look at the accelerometer would tell, but how strongly working coils show
  there is not known without a pad that has them.

## Not checked

- **On a DualSense**: nothing was felt, on a cable or over Bluetooth, and no pad was connected.
- In the game: dialogue, the scope and the camera, verbs 160 and 162, the window behind, a crash. Tests cover the
  code for them; the verbs' numbers are upstream's.
- Linux: on the cable L2's push arrives (2027-01-01; the pad's own report says its motor moves). Bluetooth not tried.
