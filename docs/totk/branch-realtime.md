# Branch fix/realtime: TotK's frame rate and game speed

next-steps.md part 1. What this branch changed, the runs and what they showed, what is ruled out, and what is left.
Written 2026-12-04.

## What changed

### TotK's build is a named build of the site table (`[[game]]`)

`site_table::load` gave `None` for TotK's build (fix/gates B10): no core site named it, and a core site's signature,
written for Ocarina of Time's code, must not be searched in another game's main. Naming TotK in one core site's
`builds` would have made every other core site with a signature be searched by it there, and every core site without
one stop the build.

The core's `game/sites/sites.toml` now ends with a `[[game]]` table:

```toml
[[game]]
build = "6fc84352"
doc = "The Legend of Zelda: Tears of the Kingdom, Nintendo Switch 2 Edition 1.4.3 (0400F2C0115B6001), main 6fc84352..."
```

A build a `[[game]]` declares is supported **by its entries alone** (`game/crates/site-table/src/tables.rs`,
`Tables::entry_builds`, `load`):

- a site (the core's or a built-in mod's) with no `builds.6fc84352` entry is left out there and never looked for by
  its signature; a required core site with no entry is no fault;
- a built-in mod with a required site that has no entry is left out whole, with why ("no entry for this game build in
  game/mods/<name>/sites.toml, which places its entries alone"), and the loader holds it back ("not available for your
  game version"): camera-centering, shadows, sprint-walk, text, voice-language, widescreen;
- a row whose entries are all `[[game]]` builds' (a TotK-only site) is left out of every other build, its signature
  not looked for there either, so TotK's sites never touch Ocarina of Time's build;
- `Tables::builds` lists the declared builds, so `game-sites`' `build.rs` makes TotK's list of placed sites and
  `game_sites::placed` answers for it.

`api::loader::native_not_here` also holds a built-in mod none of whose own sites the build places (a mod's own sites
need not be listed in its manifest).

**How later branches add a TotK site** (ultrawide, resolution, mouse camera, ...): a row in the TotK section at the end
of the core's sites in `game/sites/sites.toml` (before the named locations), named `totk.<word>`, with its signature
and its `builds.6fc84352 = { fn = "f_...", offset = ... }`, and its line in `builder/crates/sites/tests/site_owners.txt`.
Where an Ocarina of Time site has the same contract, give it a `builds.6fc84352` entry instead. Find the function and
offset in TotK's main as the builder lays it out (`work\build\image\image.bin`, `work\branch-tools\host-dis\dis.sh`;
`longshot-builder dev sites --image work\build\image --tables game` places every site over the image and says how each
was found, with no lift). A host C feature asks `game_site_placed("totk.<word>")` (`game/game.h`, exported by
`longshot-game`); the game side's Rust asks `game_sites::placed`. A rule's value is a `[[value]]` of the core's file,
whose symbol the host defines in every build. A callback in host C is an `engine` site: its function in
`host/game_host.h` and `game/crates/host-sys/src/{ffi.rs,sites.rs}`, installed in `game/crates/game-core/src/engine.rs`.
`docs/dev/reference/hooks.md`, "Another game's build", has the rule.

### The real-time step (next-steps 1.2)

TotK steps its clock by whole vsyncs. Its two step places are sites of TotK's build, inline `mul_f32` rules over the
new value `frame.vsyncs` (the frame's real time in 60 Hz vsyncs, a float's bits; 0 leaves the game's own step):

| Site | Where | The game's | With the step |
|---|---|---|---|
| `totk.frameStep` | `f_803783c0+0xa8`, after `fmul s8, s0, s1` | s8 = 60 / rate * s1 (s1 0.5 or 1.0) | s8 = s1 * vsyncs |
| `totk.globalRatio` | `f_82c3dc98+0x64`, after `fmul s0, s0, s1` (before the store to `0x83b8c438`) | 60 / rate * 0.5 | 0.5 * vsyncs |

These are TotK Recomp's set `realtime` (1.4.3 `main+0x3e5658`, `main+0x2daa54..78`), which writes its patch page's
+8 (seconds * 60) and +0 (seconds * 30). `host/totk_frame.c` writes `frame.vsyncs` at each present
(`hos_totk_frame_presented`, from `nn_vi.c` `realtime_step`): the mean of the last 5 present intervals, at most
1/15 s and at least 1/240 s (Havok's floor), a gap over 0.25 s starting the mean again and keeping the last step. 0
with Game speed Per frame at the cap of 60, and with `HOS_TOTK_REALTIME=0`.

With the sites placed (`hos_totk_realtime`: TotK, both sites placed, `HOS_TOTK_REALTIME` not 0), `whole_vsync_game`
returns 0: the frame rate cap row and `HOS_FPS_MAX` apply to TotK and a frame is shown when ready, whatever interval
its controller asks; the cap stops at 240 for TotK (uncapped is 240). A 5 s log line says the game time stepped
against the wall time: `totk: 600 frames in 5.00 s (120.0 fps, cap 120), 5.000 s of game time stepped, speed 1.000`.

### Fixes that only matter above 60 (next-steps 1.3)

- **Equipment-switch cooldown** (TotK Recomp issue #18, 1.4.3 `main+0x2b036c`): `totk.cooldownFloor`, an inline
  `scale_f32` after the `movi v1.2s, #0x34, lsl #24` (FLT_EPSILON) at `f_80590ea0+0x22b8`, in the player update's run
  of timers (`ldr s0, [x19, #0x109c]; movi; fcmp; b.hi` to `bl f_806f5da4`, the timer step). The value
  `totk.cooldownFloor` is the least float (bits 1) while the step is on, which takes the floor to 0: the countdown is
  stepped while above 0. Found by its shape: the one `ldr s, [x, #0x109c]` within 12 words of that movi.
- **Trampolines** (TotK Recomp set `bounce`, 1.4.3 `main+0x562a64`): `totk.bounceTest`, a C callback
  (`hos_site_totk_bounce`, `host/totk_frame.c`) after `ldr s0, [x8, #0x28]` at `f_8046c364+0x1ac`, before the compare
  with 100.0 and the 0.1 scale. TotK Recomp compares +0x28 * ratio (30 / time scale, the Switch 1's 30 fps value);
  here the value becomes +0x28 * 2 * ratio, 60 / time scale, what the Switch 2 Edition tests at its own 60 fps, bit for
  bit the game's at 60. Only while `frame.vsyncs` is not 0. Found by its shape: `ldr x8, [x8, #0xc8]; ldr s0, [x8,
  #0x28]; mov w8, #100.0` (the time object `[[...]+0xc8]` as TotK Recomp's notes have it).
- **Havok's floor**: the step's 1/240 s minimum and the cap's 240 maximum.

### The controller's interval 2 after a hitch (next-steps 1.1)

The 5 s vi lines now also log the controller's lowering state and its listeners
(`vi: the controller's lowering: target 1, raise count 0, hold 0, held 0, frame +0x128 ...; listeners
(object:function) ...`). With the real-time step on, the controller's interval no longer paces TotK nor sets its
step: a stuck interval 2 leaves 60 (or the cap) at the right speed. See "Runs" and "Left".

## Runs

All from the pristine test save (`profile-totk`, `-Pristine`), Continue then a walk, with this worktree's build.

| Run | Settings | What it showed |
|---|---|---|
| `realtime-1` | `HOS_FPS_MAX=120`, Continue at 22 s, cold shader cache | 120.0 fps steady from the title on, `speed 1.000`; the game's global ratio at `0x83b8c438` reads 0.248-0.252 (its own would be 0.500 at interval 1): the rule's value replaces the game's. The game read no controller for the first ~38 s (cold load), so the Continue presses were lost and it stayed on the title |
| `realtime-2` | `HOS_FPS_MAX=120`, Continue at 40/44/48 s, walk `LUP` 3 s at 95 s | the save loads (a 7 s window at 28 fps, steps held at 1/15 s, ratio 2.000), then 119-120 fps in the shrine, `speed 1.000`, ratio 0.25. Link walks from the top of the stairs to the chamber's floor in front of the gate |
| `realtime-3` | cap 60 (the default), the same script | 60.0 fps, `speed 1.000`, ratio 0.50. **The same walk ends at the same place as at 120 fps** (screenshots 10 s after the walk's start match), and the per-second picture change of the walk has the same profile: game speed does not follow the frame rate |
| `realtime-4` | cap 60, cold shader cache (`LOCALAPPDATA` an empty folder), the same walk later | 60.0 fps after the load; the controller went to interval 2 and back to 1 twice during the first loads (`the game sets present interval 2 -> 1`), never stuck; one window with 15.4 ms of frame work held 59.8 fps. The listener in play is object `1068a92ed0`, member function `0x80b77968` |

Speed is checked by the walk against wall time (the input script runs on wall time), not only by the host's own
`totk:` line, which counts what it gave the game.

## Ruled out

- Naming TotK in a core site's `builds` alone: every other core site would be searched by its signature in TotK's
  main, and those with none (anchors, `within`) would stop the build.
- The game-core `Realtime` step for TotK: it writes Ocarina of Time's graphics module (its nominal rate at `+0x2c8`,
  found by a clock-read return address only in OoT's build), so TotK's step is the host's own (`host/totk_frame.c`).
- `frame.seconds` for TotK's sites: TotK's step is in 60 Hz vsyncs (s8 = 60 / rate * coefficient), so its sites read
  their own value, `frame.vsyncs` (seconds * 60).
- The listener at ctl+0x68 vetoing a lowering to 1 (next-steps 1.1's suspect): the only listener in play (run
  `realtime-4`: member function `0x80b77968`, called through the delegate thunk `0x80b77948`) returns at once when the
  candidate (record +0) is 1; it vetoes only a lowering to another interval, when a value it reads is a whole number.
  With a maximum of 2 the lowering target is always 1, so it never vetoes in TotK.
- Making the counter timestamps right (`gpu/vk/vk_replay.cpp` NOP_REPORT_COUNTER): they are written as the replay
  records the report, scaled by 0.1 from the last present, so the GPU end (+0x138) is negative. The controller takes the
  larger of the CPU time and that, so a negative GPU end is ignored, and the listener does not read it. The real clock
  would give the replay's lag, not the GPU's time, and raise the interval (what MKW showed). Left as it is.

## Left, and where to look

- **The interval stuck at 2 after a hitch** (pace2 on main) was not reproduced here (`realtime-4`: 2 -> 1 twice). With the
  real-time step on it no longer matters for pacing or speed: the host ignores the interval and the step is the
  frame's own time. It still matters with `HOS_TOTK_REALTIME=0` or Game speed Per frame at 60. If it shows again, the
  5 s lines now say the controller's state: a `hold` that does not count down means frames still measured slow
  (CPU frame work over 15.8 ms); `held 1` or `frame +0x128` not above 0 means the controller measures nothing
  (`0x82c3e140`); target 1 with hold 0 and interval 2 would mean a veto by another listener. The fallback is the
  controller's maximum (ctl+4, frame+0x254) set to 1.
- **The attack hit list read empty on charged spear hits** (TotK Recomp set `realtime`, 1.4.3 `main+0x2906d98`,
  `main+0x2906dc0`): not found. The shape searched (two `cbz` of one register to one target just before a call, then a
  reload of a count from the stack) finds 36 places; none is the hit processing. Look for the record insert (1.4.3
  `main+0x86e1d8`, returns null when the attacker's record map at +0x190 is full) and the hit handler
  (`main+0x870158`) first, then their caller. A `jump` site with a C callback would retarget the empty-list branch.
- **Climbing speed** (set `climb`, 1.4.3 `main+0x1f497f4`, `fmov s1, #2.0` in the climb controller's velocity step
  `main+0x1f49754`): not found. Its constants 1.272 and 1.189 are not near a `fmov s1, #2.0` as movz/movk pairs; they
  may be literal loads. Search for the clamp `fmaxnm`/`fminnm` with 1.0 and 2.0 around a load of the 30 Hz ratio.
- **Hair and cloth on their own 30 Hz clock** (set `cloth`, four sites: two inlined `{seconds = factor / 30, ratio =
  factor}` stores and two calls of the out-of-line update, 1.4.3 `main+0x2a0e40`): not looked for.
- **The Insert menu's cap row and frame generation**: the row is read live by `fps_refresh` for TotK as for any game
  now (test_totk_frame_step checks the row's 120, uncapped as 240 and 30); not tried through the menu in a run, nor
  frame generation.
- **Above 120**: this PC's display refreshes at 120 Hz; 144-240 were not run. The step's floor (1/240 s) and the cap's
  240 come from TotK Recomp's Switch 1 crashes and were not tested on the Switch 2 build.
- The `totk.bounceTest` and `totk.cooldownFloor` fixes are placed and built, not exercised in a run (no trampoline,
  no equipment change in the shrine walk).
