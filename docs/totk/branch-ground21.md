# fix/ground21: the purple dashes along the ground's triangle edges (issue 21), second round

The report on v0.7.0 (RX 7900 XTX, 26.12.1 (LLPC), 3840x2160, Hebra South Summit Cave): purple dashes along the cave walls' triangle
edges. v0.6.2's change ([branch-floor21.md](branch-floor21.md)) is on in that log and the dashes are still there.

**State: a suspect that fits the pictures, and a switch for it, off by default. Not reproduced here, so not known to be the cause.
The reporter's card has to say.**

## The suspect: fragment shaders held to 32 lanes

- Every fragment stage is held to 32 lanes (`pin_subgroup`), as the game's programs were written for. 32 lanes are 8x4 pixels.
- The wrong blocks in the v0.7.0 pictures are mostly 8x4, 16x4 and 8x8 pixels, starting on the 8x8 grid, often its upper half alone: one
  wave or two. Compressed blocks (the first round's theory) are 8x8 at these formats, never 8x4 or 16x4.
- They lie on triangle edges only, where one wave holds two triangles.
- 42,591 of the 44,013 fragment programs have no subgroup operation, so nothing needs the pin there. Left to itself this PC's driver
  compiles a plain fragment shader for 64 lanes; held, for 32 (read from its own disassembly, RX 9070 XT, 26.11.2).
- TotK Recomp pins only the stages with a subgroup operation. RX 7000 players use it, and a search of its issues found no such report.
  It draws other shaders (NVN 1), so that is a hint and no proof.

`RX_VK_FRAGMENT_PIN=lanes` (`gpu/vk/fragment_pin.h`, `device_policy.h` `fragment_pin_lanes`) holds only the 1,422 programs that see their
lanes and leaves the rest to the driver. Unset or `all`: as before, on every card.

`RX_VK_NO_SUBGROUP_PIN=1`, in every release so far, pins no stage at all. It is the wider test a player can make without a new version.
Every shader is translated again at the first start with it, and at the first one without it.

## Measured here (RX 9070 XT, 26.11.2, 3840x2160, one game at a time, the reporter's two places)

| Place | all (as before), GPU a frame | lanes, GPU a frame | fps, both |
|---|---|---|---|
| Hyrule Field, 339 / -498 | 4.9, 4.9 ms | 4.9, 4.9 ms | 144 (the screen's) |
| Hebra South Summit Cave, -3232 / 2537 | 3.8, 3.8 ms | 3.5, 3.5 ms | 144 |

The pictures are the same both ways and have no dashes. With `RX_VK_NO_SUBGROUP_PIN=1` the cave is the same picture too, 3.5 ms, no error in the
log, and the first start took 24 s for the shaders. The screen's 144 Hz holds the frame rate, so the GPU time is the number to read.
What `lanes` costs on RDNA 3 is not known.

## Ruled out or less likely

- **The uniform-update index of v0.7.0**, the only change of the renderer since v0.6.2: checked over 151 million lookups before. The dashes
  "coming back" may be another place or light.
- **A material index taken from the wave's first pixel**: the ground reads its material table by an index that differs from pixel to pixel.
  A build that took it from the first lane on purpose showed no purple in the cave, and the fault would not keep to triangle edges.
- **A dropped colour output** (26.12.1's fault of issue 18): it takes a whole draw's colour, not blocks.
- Not looked at: the difference between 26.11.2 and 26.12.1. The reporter's logs are all from 26.12.1, and this PC has 26.11.2.

## Putting Link where a report was made

Outdoors the game takes an edited position. A copy of a profile with one slot of the test save, in `progress.sav`: three floats at 0x533dc, x,
height + 106, and the map's second number with its sign turned (-3232, 549.5, -2537 for a map that shows -3232, 2537, 0443). In a shrine
the position is not used (branch-hand18.md). The two places are `work\profile-i21cave` and `work\profile-i21field`.

## What is left

1. The reporter's run with `RX_VK_NO_SUBGROUP_PIN=1` in the cave. Dashes gone: make `lanes` the default for RDNA 3 with LLPC, measure on such a
   card if one can be had. Still there: the pin is not it; next the driver (26.11.2 on their PC), then `RX_VK_SELF_READ_TARGETS=0`.
2. `tests/test_fragment_pin.py` holds the rule: a stage that sees its lanes never loses the pin, and the default stays `all`.
