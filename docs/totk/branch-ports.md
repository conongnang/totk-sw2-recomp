# fix/ports: fixes and faster code from Longshot and TotK Recomp (2026-12-22)

Longshot was read from our last merge (`f11da3bc8`) to `6b341c9f`, TotK Recomp up to its state of 2026-12-21. A full
merge of Longshot was not made: 222 files conflict, much of it for Ocarina of Time or for the reorganised builder. What
follows was taken by hand.

## From Longshot (GPL-3.0-or-later)

| Commits | What | Here |
|---|---|---|
| `2616ba9f` | A recording's copy is kept while a thread reads it. Without it a submission or CallCommands could read a block the pool had handed out again: "corrupt recording at submit" | `host/nvn_native.c`; `tests/test_nvn_submit_own.py` plays the race and fails with any part of the fix taken out |
| `e509eb2c`, `a0d701df` | Each submission replays its own deferred binds; a program's code is kept until no recording binds it | `host/nvn_native.c`; `tests/test_nvn_submit_own.py`, `tests/test_nvn_program_keep.py` |
| `8f6b0d73`, `cf683ca6`, `6b341c9f` | A stale bank read; a refused present copy is reported; CNTFRQ is 31.25 MHz as on the console | `gpu/vk/`, `host/` |
| `8b627822`, `4c0d634f` | Compute pipelines compiled at once are limited by the free memory on AMD; a submission refused for memory lets go of imports and spares, then tries again. Its part about dead imports was left out | `gpu/vk/` |
| The lifter at `6b341c9f`, with `62d85c15`, `db977e25`, `bfdde321`, `2843429f`, `e8e5deb8` | x19-x28 and v8-v15 stay in a lifted function's own variables over guest calls; a summary over the dirty marks | `builder/crates/{sem,lift,llvm,passes,mir}`, `builder/rt`, `host/` (`A64_MODULE_ABI` 5) |

**The new rule for hooks:** the context's x19-x28 and v8-v15 are stale inside a host callback unless the site names them
in `args`. All 146 TotK sites were read for it: `totk.dynresScale` now names x19, and the frame object that
`nvnWindowAcquireTexture` read from x19 comes from a new site, `totk.frameObject`.

## From TotK Recomp (MIT, NOTICE.md)

| Commit | What | Here |
|---|---|---|
| `6d70bcc` | An item's icon, drawn once, waits for its pipelines instead of leaving parts out | `gpu/vk/no_stutter.h` `one_shot`; `RX_VK_PIPE_ICON=0` turns it off |
| `42adf57` | A cap of 60 or 30 on a 59.94 or 119.88 Hz display is paced at the display's rate | `host/nn_vi.c` `refresh_locked_period`; `HOS_REFRESH_LOCK=0` |
| `5c93f14`, `0e74e83` | The horse spur's recovery chime plays once, not 2 times at 60 fps and 4 at 120 | site `totk.spurChime` (`f_82212bc4+0x2c0`); `HOS_TOTK_SPUR_CHIME=0` |
| `d83fcc6` | **Not taken**: the blend between shadow cascades. It is experimental and off by default there, and it rewrites the text their own shader translator makes; here the shaders go through Eden's recompiler | |

## Measured (Linux, 32 threads, RX 9070 XT, Mesa 26.3.2; the opening to the first gameplay, 120 s a run, muted)

| Run | Before | After |
|---|---|---|
| CPU time a presented frame, cap 240, first pair (before, then after) | 13.89 ms | 12.37 ms (-11 %) |
| The same, second pair (after, then before) | 11.82 ms | 9.97 ms (-16 %) |
| Frame rate, cap 240 | 238.8 | 238.8 |
| The game's program | 549 MB | 386 MB |

CPU time is summed over all threads. The runs of one build differ by 15 to 20 %, so compare inside a pair. At caps 60 and
240 no fatal, speed 1.000, and the pictures at the same frames look the same.

The lifter's code against Unicorn (run in full by the suite; `tests/test_lifter_semantics.py`): passes with the default options, with `--slim` at
x86-64-v3, and with `--fp-native --hot-flags --hot-split`.

## Not checked

- Windows: nothing here was built or run on it.
- Anything after the first gameplay. To check by hand: the horse's spurs coming back at 60 and 120 fps, new items'
  icons, a 59.94 Hz display, a long session (the "corrupt recording" race), a card with little memory.
