# Branch fix/dsu38: motion from a DSU server (issue 38)

A player with a Flydigi Apex 6 Pro in XInput mode wants its motion from a DSU (Cemuhook UDP) server while the buttons, sticks
and rumble stay with the XInput pad. Written 2026-12-31.

## What changed

- **Three rows on Controls, Motion**: Motion from a DSU server (Off), DSU server address (127.0.0.1:26760), DSU server
  controller (Auto, 1 to 4). The last two show while the first is on. The line under the first says how the server is doing.
- **`build_core::dsu`** (builder): the protocol, the rules on what comes back, and the client on a thread of its own. How it
  works and what it refuses: `docs/dev/reference/input.md`, "Motion from a DSU server".
- **The pads connection is version 5**: the request says which server and pad, the snapshot's last part has its state and
  reading. The game and the builder must be of one build, as before.
- **The game's side**: `builder_link/motion_server.rs` (`game_builder_motion_server`), `host/motion_server.h` (which reading
  wins), a few lines in `host/pad_sdl.c` `motion_poll`. From there it is the path the motion behind Steam Input takes, so
  the sensitivity, inverts, deadzone and drift learning apply.
- **A controller's own motion wins**, always: a DualSense, a Switch pad, one read behind Steam Input, or an Apex 6 Pro that
  ApexSenseBridge shows as a DualSense.
- **`longshot-builder dev motion`**: what motion arrives, without the game (below).

## The axes

SDL's accelerometer is the protocol's times -9.80665, SDL's gyroscope (pitch, -yaw, -roll) in rad/s. From two programs that
agree: Dolphin's `DualShockUDPClient.cpp` names each direction, and yuzu's `udp_client.cpp` with its `sdl_driver.cpp`, whose
frame `host/hos_motion.h` uses. Checked by test against yuzu's map and by physics (`dsu/tests.rs`). Servers differ in
practice; a server with a sign of its own needs Invert motion X or Y, and roll has no such row.

## Runs

All windowed, from the test save at Lookout Landing with the bow held drawn (`75:ZR/...`), no controller connected, with
`HOS_INPUT_BACKGROUND=1`, `HOS_MOTION_DEBUG=1` and `tests/dsu_server.py`'s motion.

| Run | Setting, server | What it showed |
|---|---|---|
| dsu-off1 | off; a server turning all the time | The aim stands still from 4740 to 6000, no motion line in the log, and the server was never asked for anything |
| dsu-on1 | on; none came up | Ended in the first start's shader preparation. Its log had "asked for motion" every few seconds: with nobody at the port the socket was made anew each time. Fixed: one socket, one line |
| dsu-on2 | on; started at frame 3000, stopped at 5040, again from 5400 | Asked within a second both times. The aim turns with the server, stands still while it is stopped (shots 5100 to 5340) and turns again after. The rates in the log slid (-0.083, -0.032, +0.129 turns a second): the server turned at one exact rate, which the drift learning every pad has takes for a pad on a table. No hand does that; the server now sways as one |
| dsu-hand | on; turning 3000 to 5700, then its front going up and down | Rates of about 0.083 turns a second (30 degrees), no drift learned. To the right the view goes right, front up it goes up, and each comes back to where it was |

The build before the branch was not run beside dsu-off1: off is compared with what the code did (no server asked, the
same readings), not picture by picture.

## The Apex 6 Pro itself

It was not connected, so nothing here was tried on one. From SDL's source at release-3.4.20, the version shipped:

- SDL's Flydigi driver knows the Apex 6 and Apex 6 Pro (device ids 149 and 150; USB 37d7:2502) with gyroscope and
  accelerometer. It is on in our builder. It takes the controller only when the controller says a third-party program may,
  which is Flydigi Space Station's "Allow third-party apps to take over mappings".
- With that on, the game should have its motion with no DSU server. But SDL then takes the whole controller: the Xbox pad it
  shows goes, and rumble goes by Flydigi's own HID command instead of XInput. X-Haptics makes its effects of XInput rumble,
  so they are probably lost. Not verified.
- Device id 152 (the Phantom Blade Zero edition) is only in SDL versions after 3.4.20. The id of the reporter's edition is not
  known.
- **Reading its motion directly beside XInput** may work: its vendor interface sends input reports (5A A5 EF, the gyroscope at
  byte 17, the accelerometer at 23, by SDL's driver). Whether it sends them while no program has taken the controller is what
  has to be seen first. `longshot-builder dev motion` with the controller plugged in shows it: reports of that form with
  moving values mean a reader like `hid_imu`'s would do. No reader was made on that guess.

`longshot-builder dev motion [--seconds N]` opens the HID interfaces for reading alone and sends the controller nothing. Its
`--sdl` lists what SDL finds, and there SDL's drivers do talk to the controller.

## What is left

- A run with an XInput pad connected (its buttons and rumble beside the server's motion), and with a DualSense, whose motion
  must win: only the rule is tested (`tests/test_dsu.py`), no pad was there. The rows were not looked at in the menu.
- A real DSU server (PadForge, a phone) and a real pad: not tried. The fake one is `tests/dsu_server.py`.
- Linux: the code is the same and `tests/test_host_names_linux.py` passes, but nothing was built or run there.
- `--sdl` was not tried with a controller.
