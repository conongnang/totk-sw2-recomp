# fix/camcrash: the Purah Pad camera's crash reading guest 0x3c10 (issue #4)

## The report

GitHub issue #4 (v0.1.1, one occurrence): after 36 minutes of play the game stopped the moment the player opened the
Purah Pad camera: 0xc0000005 on ModuleSystemWorker3, reading guest 0x3c10, guest backtrace `0x821ffec4 0x821ff714
0x8039a818 ...`, x1 = x20 = 0x3c00, x19 = 0x106bd82c00.

## What the code is (static reading of `work\build\image\image.bin`)

- **The crashing function** is f_821ffa9c, a state of the camera's object (x19, class with vtable 0x838893c0, made by
  f_80c8e9e4, 0x278 bytes), called from its update f_821ff634 (the frame 0x821ff714) when the camera mode starts. At
  0x821ffcb0 it loads x23 = `[[[GOT 0x83ac2e30]] + 0x128] + 0xcc0`: the graphics manager's (`+0x128`) slot for whoever
  takes the object pick, which the camera itself registers (f_821ff448: `f_81f918a0(manager, x19 + 0x218)`; cleared by
  f_81f918c0 at the end of the mode and in the destructor). x23 is the camera's own `+0x218` block: a byte "a pick
  arrived", `+0x8` the pick's value, `+0x10` its screen box (floats).
- **The pick**: each frame the game draws the objects under the view's centre into a small integer render target,
  each pixel the address of the object's *pick record*, and reads one texel back frames later: f_8044d094 maps the
  read-back texture, reads the texel at (0, 0) as four 32-bit channels (f_8068f650) and packs them,
  `R << 48 | G << 32 | B << 16 | A`, into the view entry's `+0x1750` (entries of 0x1848 bytes in `[manager+0xb00]+0x18`);
  the box from two more read-back targets into `+0x1758..+0x1767`. f_806d67a8 copies the entry (f_81f6ac80) into the
  registered block and sets its byte.
- **The load**: at 0x821ffe14 the camera loads `x20 = [record]`, a tagged pointer: bit 0 set is an object used only as
  a key (f_82200edc); bit 0 clear is an actor, which it links (`bl f_8018d6ac` at 0x821ffec0 with x1 = x20: reads the
  actor's +0x10, +0x24, +0x1a8, writes the link record's +0x40..+0x57) and asks for its component (f_80268754:
  +0x228, +0x1c8, then that object's +0x20). Issue #4's word was 0x3c00 (a half float 1.0), and f_8018d6ac read
  0x3c00 + 0x10.
- **What the runs found**: in this port the texel read back is always (0, 0x10, 0, 0) or zero (the read-back textures'
  memory: `00 00 10 00 00 00 00 00`, agl format index 39, pitch 128, two buffers in turn at `entry+0xac8+i*0x640+0x330`;
  the render target the pick draws into is named `ActorDetector(color0)`, requested in f_81f6acd0). So the record is
  always 0x1000000000, the heap's first byte, whose first word is 0x3c00: **the camera crashed the first time it opened,
  every time**, not after a long session; the reporter had not opened it before (run camcrash-main below, on main's
  build: the issue's registers exactly).
- Two more readers load the same word from the same block: f_820af5dc (+0x40, `ldr x0, [x8]`) and f_820bd4f8 (+0x3c,
  `ldr x20, [x8]`).
- **TotK Recomp** has the same class at the abilities' pick (Ultrahand and Recall: `runtime/ov_ability.c`, patch set
  `ability_guard`, "the random crash reading 0xffffffffffffffff during an ability pick", found by UltraTears): the
  holder the pick hands over can be reused memory by the time the game follows it; its link function main+0x155ec is
  the same as f_8018d6ac here. It patches nothing at the camera.

## The fix (083eabb4, test a361a322)

`host/totk_pick.c`: the three loads of the pick record's first word are `replace` sites (`totk.pickTargetCamera`
f_821ffa9c+0x378, `totk.pickTargetB` f_820af5dc+0x40, `totk.pickTargetC` f_820bd4f8+0x3c, engine C callbacks, TotK's
build only). The callback loads the word, or gives 0 (an empty pick: each reader skips it, for that frame) where the
game's own code would fault on the target: the record not mapped, the actor not mapped over +0..+0x22f, a link record
the game follows not mapped or in the image, the component or its object not mapped (`hos_mem_region`). Every other
word goes on exactly as read; a null or tagged word unchanged. A dropped target is logged (`totk: pick target dropped at
the camera, the game would fault on it (...)`, the first 20 and then powers of two). `HOS_TOTK_PICK_GUARD=0`: the
game's loads as shipped. `HOS_TOTK_PICK_LOG=1`: a line for each new target the camera reads (record, word), and (site
`totk.pickReadback`, f_8044d094+0x1b0, `before`, 7b3774a3) a line for each new read-back texel: its channels, the
texture, the accessor's data address, its 8 bytes, format index and pitch.

Test: `tests/test_totk_pick_guard.py` (the rows, the bindings, and the callbacks over a fake guest memory: issue #4's
word, unmapped records, actors, link records, components; live, tagged and null words as read; the guard off and
another game).

## Runs

Profiles: throwaway copies of the test save (`work\profile-cam`, `work\profile-cam2` in the worktree; on main
`work\profile-camcrash`), Lookout Landing. The Purah Pad camera is on the ability wheel (up-right of Ultrahand), not on
the d-pad: hold L (`L/2200`) with the right stick up-right (`RUP/1400`, `RRIGHT/1400`), then `L/150` brings the last
ability (the camera) back; A takes a picture, B closes it (UP held opens the materials strip, the right stick's click
the Scope). Script: `21:A,23.5:A,25.5:A,27.5:A,29.5:A,31.5:A,80:L/2200,80.6:RUP/1400,80.6:RRIGHT/1400,88:B`, then every
8.5-11 s `L/150`, `RRIGHT/700`, A every third time, `B`, `B`, a walk every fifth (`work\cam-script2.txt`).

| Run | Build, settings | Result |
|---|---|---|
| camcrash-main, 130 s | main's game build (2026-12-04, no guard), 2560x1440 | **crash** at 76 s, the first camera open: `CRASH: exception 0xc0000005 (read 0x100000003c10, guest 0x3c10)` on ModuleSystemWorker3, x0 0x100c5ecc90, x1 0x3c00, x3 0x5e7e673b: the issue's registers |
| cam-1, 620 s | fix, d-pad UP as the camera (wrong: no camera opened) | no pick reached; kept as the control |
| cam-d1..d3 | short runs finding the camera's input | UP tap does nothing, UP held the materials strip, RS the Scope, L the wheel with the camera at up-right |
| cam-2, 620 s | fix, 2560x1440, HOS_TOTK_PICK_LOG=1 | 56 camera opens, no crash; every pick dropped (`record 0x1000000000 word 0x3c00`, 128 by the end, all at the camera reader); the viewfinder shown (album 10/64), pictures taken: the album went from 20 to 36 files |
| cam-4k, 620 s | fix, 3840x2160 | the same: no crash, 60 fps, picks dropped (64 and more) |
| cam-rb1, cam-rb2 | fix + pickReadback, RX_VK_LOG_COPY | texel `0 0x10 0 0` or zero in both buffers; no texture-to-texture copy at all in the run (the read-back textures are drawn or stored into directly) |

`tests/test_totk_pick_guard.py` passes. `cargo test -p sites`: `the_worker_outcome_sites_are_listed` fails, as it does on
main already for `totk.audioDrain` (a TotK-only outcome site the e0f3ccfa table does not place); the three pick sites add
to the same list.

## What is left

- **The pick's value**: why the read-back texel has only its high 32 bits (0x10, the heap's 0x10_xxxx_xxxx) and never
  the low ones, whatever the camera points at. With the guard the camera works and takes pictures, but it never picks
  an object, so whatever the game does with the target (naming it in the viewfinder, the Compendium's entry from a
  picture) does not happen. Next: a frame dump at a camera open (`RX_VK_DUMP`) of the pass into `ActorDetector(color0)`
  and what writes the two linear textures; the shader's output of the record address (a 64-bit value from a constant or
  a global load, split into four 16-bit channels: a lost low word points at the translator's 64-bit or global-memory
  handling, or at the uniform the CPU fills). `HOS_TOTK_PICK_LOG=1` prints the texel each time it changes.
- The abilities' pick (TotK Recomp's `ability_guard` site, Switch 1 1.4.3 main+0x1bd0138) is not guarded here; if it
  reads the same kind of texel it may fault the same way (not seen in the runs, which used no ability).
