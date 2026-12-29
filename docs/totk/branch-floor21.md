# fix/floor21: purple squares and dotted lines on floors and in caves (issue #21)

The report (v0.6.1, RX 7900 XTX, driver 26.12.1 (LLPC), 3840x2160): "pixilated" areas in shrines, "spiderweb-like lines" in caves
and darker places. The pictures show squares of 8x8 pixels in purple and other colours no ground layer has, and dotted lines along
the terrain's triangle edges.

**The second round, with v0.7.0's pictures and another suspect: [branch-ground21.md](branch-ground21.md).**

**State: a cause that fits the pictures is shown by a probe on this PC's card, but the game does not show the fault here even when
the driver may compress (below). Issue 21 is not known to be fixed.**

## Cause (very likely): AMD's colour compression, read by the draw that writes it

- TotK's ground materials sample the G-buffer they are drawn into. The renderer attaches and samples a colour target in `GENERAL`
  and tells the driver nothing of it.
- With compression on, a draw that writes some pixels of an 8x8 block reads others of that block as noise.
- An RX 6800's driver leaves the renderer's images uncompressed, because their formats are mutable
  (`VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT`) and no list of formats is given. So it was never seen here.
- From RDNA 3 all formats share one encoding, so the flag need not turn compression off. Mesa's driver has it so (`radv_image.c`).

| Evidence | What it says |
|---|---|
| The squares lie on the 8x8 grid: 3,000 to 3,500 colour edges at x and y mod 8 = 0, 250 to 550 elsewhere | Whole blocks went wrong, not pixels |
| The dotted lines follow triangle edges, where no pixel is covered twice | Not two triangles racing for a pixel |
| The probe on the RX 6800 (26.10.1), images as the renderer makes them | 0 wrong pixels |
| The same with a list of formats, which lets the driver compress them | 8,700 to 19,700 wrong pixels at 2048x2048 in 6 turns, in each of RGBA8, R32F, RGB10A2, RG11B10F, in whole 8x8 blocks |
| The same with the feedback loop usage bit | 0 wrong pixels, also at 3840x3840 |
| **Not shown** | That AMD's Windows driver compresses these images on RDNA 3, and that the usage bit turns it off there |

The probe is `gpu/vk/tests/self_read_probe.cpp`: triangles that sample the target they write, each pixel once, with the images made
by the renderer's own rules. No game, no window, about 5 s:
`python -I -B tests\test_self_read.py --gpu --keep work\self-read-probe`. **The exe left in that folder, run on an RX 7000 card, settles the
question**: `as before` must show wrong pixels and `as before, the fix` none.

## The candidates, in order

1. Compression read inside a feedback loop: above.
2. No barrier between a pass's write and a later draw that samples and writes that target. A real hole, closed here. On its own it
   gave 0 wrong pixels in the probe, and it would leave old pixels rather than noise.
3. Two triangles of one draw overlapping (TotK Recomp's 07058f9e and 1e63b98). It makes dark blocks that flicker, not purple ones, and
   cannot make lines where nothing overlaps.
4. The LLPC compiler of 26.12.1. Nothing points to it beyond the driver's name in the report.

## What was done

- **Targets uncompressed on AMD's drivers** (`gpu/vk/self_read.h`, `vk_texture.cpp`): the usage bit where the driver has the feedback
  loop extension, `VK_IMAGE_COMPRESSION_DISABLED_EXT` where it has compression control (RADV). By the driver, not by the card:
  nothing changes on an RX 6800. NVIDIA and Intel are left alone.
- **A pass of its own** for a draw that samples a target it writes, when its pass wrote it before (`draw_hazards`). On everywhere.
- **Soft ground materials depth first**, after TotK Recomp's 07058f9e (La2o). Another fault, not reported here; the same materials.
  On except with Intel's Windows driver, where it was not tried.
- **The log**: every program that samples a target it writes, up to 64, with the formats (`*`: sampled and written). The first twelve
  used to be all of one program's small passes.

| Switch | Default | |
|---|---|---|
| `RX_VK_SELF_READ_TARGETS` | on with AMD | `0`: as before |
| `RX_VK_SELF_READ_PASS` | on | `0`: as before; `HOS_AB` may flip it |
| `RX_VK_SELF_READ_DEPTH_FIRST` | on, off with Intel's Windows driver | `0`: once; `HOS_AB` may flip it |
| `RX_VK_TARGET_COMPRESS` | off | `1`, a test: lets RDNA 2 and older compress the targets, as RDNA 3 very likely does |

## Left out

- 1e63b98 (overlapping decal pieces; the dining hall of Hyrule Castle): another fault, about 1,200 lines, reads the indices as it
  records. Not seen here.
- e93832c: makes TotK Recomp's barriers inside a pass cheaper. This fork has none.
- The feedback loop layout itself, which TotK Recomp uses: it needs every target's layout followed across the recording threads. In
  the probe the usage bit alone does the same on this driver.

## Checked, and not

- `test_self_read` (new), `test_vk_cmd_fast`, `test_device_policy` pass, and fail with each part of the fix taken out (eight ways).
- The changed files were checked for syntax only, with stand-ins for the made shader headers. **No build, no run of the game.**
- Failing before this branch too on this PC: `test_bc_storage_views`, `test_dev_ab`, `test_driver_env_choose`; `test_draw_binds` and
  `test_sparse_bc_usage` ask for `g++` and pass with clang.
- Merges into main a6508d7 without a conflict, and these tests pass there. With fix/tr-render there is one, in
  `draw_begin_recording`: two lines added at the same place, both stay.
- Not known: what uncompressed targets cost on RDNA 3; what the extra passes and the second draws cost anywhere; RADV.

## In the game (2026-12-27, RX 6800, 26.10.1, main `e811ebe`): the fault was not reproduced

`RX_VK_TARGET_COMPRESS=1` with `RX_VK_SELF_READ_TARGETS`, `_PASS` and `_DEPTH_FIRST` at 0, so as before the change and with a list of
formats, 66 to 78 s each: Rasitakiwak Shrine with its pebble floor (`cp-bad-5`, `cq5-bad`), the gravel path in Hyrule Field
(`cp-bad-2`), Hyrule Field and Akkala (`cp-bad-1`, `cp-bad-3`). The pictures were looked at, the shrine's also at
3840x2160: no squares and no dotted lines. About 100 to 230 draws a frame sample a target they write.

So the probe's fault does not appear in the game on this card. Either the driver leaves the game's own targets uncompressed all the
same, or the cause above is incomplete. Which of the two was not looked into. **Only an RX 7000 card can settle it**: the probe there
first (above), then the game with and without `RX_VK_SELF_READ_TARGETS=0`.

With no switch the picture is right (run `m4-view`), and the log has the line on uncompressed targets; a frame has 1 to 3 passes
ended before such a draw and 18 to 38 draws recorded depth first. The changes stay: a real missing barrier is closed, and the
uncompressed targets are asked for on AMD alone.

Depth first leaves no holes: Link standing still on the shrine's pebbles (`ab-wood`) and its wood (`ab-wood2`), the switch flipped every 3 s
in one run (`HOS_AB=RX_VK_SELF_READ_DEPTH_FIRST=0,3,46`), 3840x2160: the same picture both ways. There 384 to 408 of 765 such draws a frame
are recorded twice; in `ab-wood` no difference in frame time shows (12.0 ms with it, 12.3 without; the 95 % interval -0.4 to +0.9 ms). The
other two changes' cost was not measured.

## An RX 9070 XT does not show it either (2026-12-29, driver 26.11.2, LLPC)

The probe on that card: 0 wrong pixels in every row, in all four formats, the compressible images too. So the fault is not of every
AMD card since RDNA 3, and this card cannot say whether the fix works on an RX 7900 XTX. **Issue 21 still waits for its reporter**: v0.6.2 on their
card, and if the squares are still there, the same place with `RX_VK_SELF_READ_TARGETS=0`, and the probe.
