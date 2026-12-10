# Branch fix/batch2: recomp-audit ranks 3-7

Batch 2 of [recomp-audit.md](recomp-audit.md). Branch `fix/batch2` from main ea4f0e418, worktree
`D:\git\totk-sw2-wt\batch2`. Written 2026-12-10.

## Rank 3: GetCommandMemoryUsed after CallCommands (TotK Recomp 054390e, 7795c0a)

The port inlines a called or copied recording into the caller (`host/nvn_native.c` `inline_recording`) and added the
inlined records' bytes to the command memory it reports (`hw_used`) for both. On the console a call takes control
memory only (one 24-byte entry a called handle, which the game's inline copy of the driver's call writes on Switch 1)
and a copy adds the copied recording's hardware size. The game sizes renderer pools from these numbers; MacNativeGames
measured 40 bytes on the original driver where their port said 88, and traced a renderer heap crash near Zora's Domain
to the larger sizes.

Fix (`73b10a66b`): `copy_prefix` keeps the recording's hardware size (`hw`, set at EndRecording from `hw_used -
hw_start`); `rec_account_inline` adds nothing to `hw_used` and 24 bytes to `ctl_used` for a call, `hw` for a copy;
AddCommandMemory during a recording keeps the recording's size whole. A log line at 1024 calls and each power of two
after says how many bytes of call records are no longer counted. Test (`7449ed400`, fails on main):
`tests/test_nvn_call_memory.py` compiles the helpers and the real Get*MemoryUsed / AddCommandMemory bodies and plays a
callee with two binds, a caller with a bind and a call, a copy, a call-only buffer and memory added mid-recording.

Run c1 (below): the game called recordings 16.8 million times in 170 s (1,024 by the title, 4,096 by the world's
start), 16.1 GB of call records that the old accounting reported as command memory. The run held 60 fps with no fatal.
Zora's Domain is not reachable from the test save, so the crash TotK Recomp names was not reproduced here: **hand
check**: play near Zora's Domain on this build.

Assumption: the 24-byte control entry a call is Switch 1's driver; the Switch 2 driver's may differ. What matters to
the game is that a call adds no command memory and some control memory, which holds on both.

## Rank 4: charged spear hits above 60 fps (TotK Recomp f3efc58, project-snail)

1.4.3's function (main+0x2906d98..0x2906df4) occurs once in the Switch 2 image, instruction for instruction:
`f_82a039c0`, the two loops' `cbz w8` at +0x37c and +0x3a4, the stale read `ldr x8, [x21]` at +0x3c4, the game's own
count check `ldrsw x8, [sp]; cbz w8` at +0x3d4. Found by byte search of 1.4.3's words (`work\s1\main143.bin`), which
fix/realtime2 could not do without the Switch 1 main.

Fix (`e701937f3`, test `e48717a33`): one `jump` site, `totk.hitListEmpty`, before the stale read: with the hit count at
`[sp]` 0 it jumps to the game's count check (TotK Recomp retargets both `cbz` there; the one site covers both, since
nothing else reaches the read with an empty list). In `host/totk_guards.c` beside batch 1's guards (`HOS_TOTK_GUARDS=0`
turns it off; a skip is logged). Placed: `lift: 86 hook sites placed`, `gen\edits.txt` `82a039c0 ... site:
totk.hitListEmpty`.

Not reproduced: the test save has no enemy near and a charged spear swing that lands needs one. **Hand check**: at a
frame-rate cap of 120 or more, charge a spear (hold Y) and hit an enemy several times; the log shows `empty
charged-attack hit list skipped` when the guard acts, and the game should not crash. As fix/realtime2 noted, in this
port a stale slot may read a mapped stale pointer instead of faulting, so the old build may misbehave without a crash.

## Ranks 5-7: counted first (`2ec600b9e`)

`RX_VK_CENSUS=1` (`gpu/vk/vk_draw.cpp`): each program that draws with a dual-source blend factor or an alpha test
function other than ALWAYS, and each depth texture sampled as data (no compare) through a linear filter, told once (40
a kind) with running counts at powers of two.

Run c1, 170 s from the test save at Lookout Landing (walking, a bow drawn and turned, Ultrahand, the menus):

| Rank | What | Count | Verdict |
|---|---|---|---|
| 5 | dual-source blend factor on a blending target | 0 | not reached here |
| 6 | alpha test other than ALWAYS | 0 | not reached here |
| 7 | depth sampled as data through a linear filter | 6 programs, over 16,000 bindings (a lower bound: memoised bindings are not seen) | **reached**: program c52f4ba1fdbbc83c (sampler 259) on the 320x180 and 160x90 depth reductions every frame, 7e101c436e0af897 on a 192x192 depth, ac8687f501fe6eb2, 2f8eef3e32e2fd43, fc3a7c3dbc7e3de0 on the full 2560x1440 depth (samplers 350, 259, 603; min filter 5, mag 1) |

Rank 7's port (and ranks 13, 14, 18) goes on in `fix/renderstate`, based on this branch.

## Runs

| Run | Settings | Result |
|---|---|---|
| c1, 170 s | pristine test save, fast Continue, `RX_VK_CENSUS=1`, script as above | the counts above; 60 fps after the first 20 s (50, 60, 54, 34, 56 while the world loaded), no fatal |

## What is left

- Hand checks: Zora's Domain (rank 3), a charged spear at 120 fps on an enemy (rank 4).
- Ranks 5-6 could still be reached elsewhere (shrines, the Depths, the sky); `RX_VK_CENSUS=1` tells it in any run.
