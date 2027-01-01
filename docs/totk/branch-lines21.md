# fix/lines21: the coloured dashes on terrain (issue 21), third round, and a lost device's log (issue 33)

**Issue 21 is not fixed.** The cause is narrowed down and not shown: no card here has the fault (RX 9070 XT, 26.11.2; the report is an RX 7900 XTX,
26.12.1, LLPC). `RX_VK_NO_SUBGROUP_PIN=1` did not help the reporter, so the 32-lane pin is ruled out.

## What the pictures say

Measured on the reporter's three screenshots: a wrong area is one triangle's pixels inside one 8x8 pixel tile, never more, and only in tiles a
triangle edge crosses. Some such tiles are right and some wrong. Each piece is nearly one flat colour (magenta, black, green, yellow)
without the ground's texture, and it is darker in shadow: depth and light are right, the ground's own colour is wrong. One triangle in one
tile is what the GPU hands to the pixel shader as one packet, so a wave with more than one triangle in it is the likely place.

## The terrain's program (cave, `c77578b3eaadee11`)

- It samples none of the targets it writes, discards nothing, and reads no texture through an index that needs NonUniform on a descriptor.
- Its one flat input (location 2, y) packs four material numbers. All three corners give the same one.
- Six samples take their level by derivatives inside a branch that differs by pixel. That is undefined in the 2x2 blocks the branch cuts, not
  in a whole 8x8 tile.
- It writes slots 1, 3 and 7, with empty slots between.

## What a wrong input looks like (tried here with a test build, not in git)

The program's inputs were overwritten in every other 64x64 square, in the cave:

| Input overwritten | Seen |
|---|---|
| the material numbers, all 127, or all 0 | squares barely seen, no purple |
| the corner weights (location 3), 20 or -20 | no squares seen |
| location 6 (three interpolated values), -1000 | flat green squares, the kind of colour in the pictures |

So a wrong material number, the first guess, is unlikely. An interpolated input far out of range gives flat, strong colours. That shows what
could look like it, not that it happens.

## Causes, most likely first

1. **The driver's compiled pixel shader reads an interpolated input wrongly for one triangle of a wave** (LLPC 26.12.1 on RDNA 3). For: the shape of
   the pieces, the test above, no broken rule found in the program that fits, 26.12.1's other fault with this kind of program (issue 18). Against:
   nobody has seen it go with another driver or without the optimizer.
2. **Compressed colour targets** (DCC). For: the 8x8 tiles, and the ground materials drawn on top do sample what they write. Against: the terrain
   does not, noise would not be flat, and v0.6.2 turned the compression off. AMD's published driver source (xgl, `barrier_policy.cpp`)
   leaves an image with the feedback loop usage bit uncompressed in GENERAL, which is what the renderer uses. The Windows driver may differ.
3. **Depth compression or the depth test.** Against: depth is right in the pictures, and v0.6.1 had the fault before both the native depth range and
   the depth-first draws came.
4. **Derivatives in the branch.** Against: it can spoil 2x2 blocks only, and it picks a texture level, not a colour.

v0.6.1 has the fault, so nothing v0.6.2 brought (`RX_VK_NATIVE_DEPTH`, `RX_VK_SELF_READ_*`) can be its first cause.

**A rule not kept, left as it is:** a draw that samples a target it writes needs a pipeline made with
`VK_PIPELINE_CREATE_COLOR_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT` (VUID-vkCmdDraw-None-10795), or the dynamic state, which AMD's driver here lacks. We set the
image's bit only. The terrain is no such draw, and no use of the flag was found in the parts of xgl read, so it is no fix for this
issue. It would add a bit to the pipeline key and rebuild those pipelines.

## The reporter's runs (v0.7.1, one line in `totk_ns2e_env.txt`)

1. `RX_VK_NOOPT=1`: every pipeline without the driver's optimizer. Gone: the compiler, and those programs can be built without it on such cards.
   Still there: not the optimizer. Tried here in the desert and the cave (below): the first start is slower, the picture the same.
2. Only if still there: AMD's driver 26.11.2, which this PC has. Gone: 26.12.1's fault, to be reported to AMD.
3. Only if still there: `RX_VK_SKIP_PROG=c77578b3eaadee11` in Hebra South Summit Cave. The walls lose their ground colour; dashes that stay are drawn by the
   materials on top, so cause 2 moves up. Not tried here.

## Issue 33: device lost at the title (RX 6700 XT, 26.12.1, v0.7.1, no log)

Not reproduced, cause not known. The report's stack is most likely the end of the game after the loss, which
says nothing of its cause. No build of v0.7.1 with symbols is
on this PC, so its two places in `longshot_vk.dll` are not named.

A lost device's log said the driver's fault address, where the driver has one, and no program unless `RX_VK_CHECKPOINTS=1` was set. Now it also
lists the passes and dispatches the GPU had not finished (`gpu/vk/last_work.h`, lines `vk: last work:`): size, targets, draws, first and last
program, at most 40 lines. It is a ring in memory, written once a pass and dispatch; the GPU is asked for nothing. `tests/test_last_work.py`.

## Runs

RX 9070 XT, 26.11.2, 2560x1440, windowed, other games beside them, so the times are no measurement. `work/run-i21-<name>.err`.

| Run | What | Result |
|---|---|---|
| l1-base, l1-noopt | desert (-3290, 2512), without and with `RX_VK_NOOPT=1` | the same picture; 60 fps (the game's cap), GPU 2.8 ms a frame both; run length 29 s and 57 s, the longer one building its pipelines anew |
| l2-clab, l2-clab0, l3-w50, l3-wneg, l3-uv | cave, test build, inputs overwritten | the table above |
| l2-lab, l2-lab0 | desert, material numbers overwritten | no squares seen |
| l2-lost, l3-lost | desert, `device_lost()` called by a test build after 14 s (no real loss) | the new lines are in the log (79 items not done; none in the second) |
| l4-cave, l4-field, l4-cavenoopt | the branch as committed | right pictures, 60 fps, no error |

Repeated passes folded into one line, and "not sent yet", came after l2-lost: only the test has run them.

## 2027-01-01: the v0.8.0 log, and anisotropic filtering moves up

- **The `RX_VK_NOOPT=1` run was not made**: the v0.8.0 log lists no such switch. The fault is there in daylight too: desert sand and snow.
- **The open-air ground does sample what it writes** (desert: `17c559c67b5ed7ad`, `0465d927bf9e4f18`, mask 0x8a: colour, normals, linear depth;
  `f604a63756ff5d67`, mask 0x80). What is said above of the terrain holds for the cave's program alone, so cause 2 is not ruled out by it.
- **Anisotropic filtering, not looked at before.** The row is 16x by default, the game asks for 1x or 2x, and the reporter's log has 16x. Longshot's
  pull request 910: dashed bright lines along edges on an RX 7900 XTX at 16x, none at Game's. That fix (images of one level) is here. TotK
  Recomp leaves the game's level by default (2652bbc55) and raises only samplers that repeat on U and V (5dcac1998). The second is taken over now.
  The ground tiles, so its own textures still get 16x: **the rule alone is not expected to mend issue 21.** For: lines along triangle edges, the same card,
  flat colours. Against: a wrong gradient spoils 2x2 blocks, and the pieces are one triangle in an 8x8 tile.
- Not shown here: the desert is clean on the RX 9070 XT (RADV) at 16x and at Game's, and with `RX_VK_SELF_READ_TARGETS=0`.

## What is left

- First, as it needs no file: the reporter sets **Anisotropic filtering** to **Game's** in the Insert menu, at the same place. Gone: that is the cause, and the
  default or the ground's samplers change.
- Then the reporter's run 1, then 2, then 3.
- If all leave the lines: a switch that has such draws sample a copy of the target.
- Issue 33: the log of a loss.
