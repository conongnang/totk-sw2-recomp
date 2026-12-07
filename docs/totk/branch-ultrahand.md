# Branch fix/ultrahand: Ultrahand never targets an object (issue #5)

Written 2026-12-07.

## The report

GitHub issue #5 (v0.1.1, RTX 4060): Ultrahand enters (the green hand, the camera turns, B cancels), but no object ever
highlights and A grabs nothing, at any distance. This blocks the intro shrine. Mouse camera was Native.

## Cause

The cause is in the shader translator: the Ampere-to-Maxwell lowering of a wide local load
(`gpu/vk/eden/shader_recompiler/frontend/ampere/lower_to_maxwell.h`, case `0x983`, LDL). The lowering splits LDL.64 and
LDL.128 into 32-bit loads, one per register. When the address register is one of the destinations (`LDL.64 R8, [R8]`),
the first load overwrote the address. The second load then read from the loaded word + 4 instead of the base + 4.

TotK finds the object under the screen's centre on the GPU:

- The objects near the view's centre are drawn into a 2560x1440 RGBA16 UNORM ID target. Each pixel holds the address
  of the object's pick record as four 16-bit channels, read from c11[0x1c0].
- Passes then reduce that target, keeping 64-bit addresses in local memory:
  - 2560x1440 → 64x64: program b71d1329e133f13c.
  - 64x64 → 16x16 → 4x4 → 1x1: 749bbb4374cd9bf3.
  - Ultrahand's candidate list: the vertex stage of 713432e014cd6063, which writes 64 bytes into a buffer the CPU
    reads, two buffers in turn.
- Every one of these loads an address back with such an LDL, so each address lost its low 32 bits. The IR dumps show
  it: the second LoadLocal's address is `IAdd32 <the first LoadLocal's value>, #4`.
- The results:
  - Ultrahand's candidate buffer was all zeros every frame, so there was no target.
  - The Purah Pad camera's read-back texel was (0, 0x10, 0, 0): the record 0x1000000000, the heap's first byte. That
    is issue #4's crash, which fix/camcrash guarded without finding its cause.

Ruled out on the way:

- **The depth queries' frame check** (TotK Recomp's set `qstamp`, f_8074a9a0): the results were exact (run uh1, with a
  trace site that was then dropped).
- **The render thread**: the same with threaded rendering off (uh9).
- **The display patches**: uh4, inconclusive and not needed once the cause was found.
- **The view swizzles of the RGBA16 targets** (uh14, uh21).
- **The write-back to memory**: the ID target itself held the full addresses, B and A non-zero in frame dumps uh7 and
  uh19. The loss happened in the reduction passes.
- **Upstream Longshot's fix #3039** (local loads across the reserved registers): it is in main and did not fix this
  (uh13 on the merged tree).

## Fix

`c137d14f4`: in the LDL lowering, the destination that is also the address register is loaded last. Test `9708a9c20`:
`gpu/vk/tests/ldl_alias_test.cpp`, added to `tests/run_all.py`. It covers LDL.64 and LDL.128 with the address register
inside, at the end of and outside the destinations, and one word. On main it fails (6 errors); with the fix it passes.

This is a generic translator fix, not TotK-gated: the lowering is wrong for any game. It changes the translator stamp,
so the shader store and program caches are made again.

Also on the branch, diagnostics only (`a7447a9da`):

- `RX_VK_LOG_READBACK_AFTER=<present>`: what an invalidated range holds after the invalidate.
- `RX_VK_WATCH_RANGE` now also logs reports into the range.
- `RX_VK_IR_DIR=<folder>`: `RX_VK_IR`'s dumps go into a folder the sandbox grants, such as the shots folder. Use it with
  `LONGSHOT_SHADER_STORE=0` and `work\game\cache\longshot_programs.bin` removed, so the program is translated again.

## Runs

All from the test save copied into the worktree's `work\profile-totk`, at Lookout Landing:

- Continue: `21:A,23.5:A,25.5:A,27.5:A,29.5:A`.
- The ability wheel: Ascend is selected in the save, Ultrahand is to the right on the wheel (`L/2500` with `RRIGHT/1500`).
- The Purah Pad camera: `L/2200` with `RUP/1400` and `RRIGHT/1400`.
- Something to grab: drop a weapon from the inventory (PLUS, the Magic Rod at row 4 column 3, A, Drop), walk away, turn
  back.

| Run | What it showed |
|---|---|
| uh1 (before) | Reproduced: Ultrahand active, the dropped rod under the crosshair, no highlight, A grabs nothing. Depth query results exact (0 frames late) |
| uh2, uh3, uh5, uh6 | With Ultrahand on, two 64-byte buffers (`0x119cf76700`/`+0x40`) are read back every frame, always all zeros. Program 713432e0's vertex stage writes them |
| uh7, uh19 (frame dumps) | The ID target holds full addresses. b71d1329's 64x64 output and 749bbb43's outputs keep only G = 0x10 (the high half) |
| uh11, uh12, uh18, uh20 (IR dumps) | The reductions' and 713432e0's IR: the second local load addressed by the first one's value |
| uh15, uh16 | The camera's read-back is the 4x4 RGBA16 target #5226 that 43e7c321 renders from the 1x1 result: texel `0 0x10 0 0` |
| uh13 | The upstream merge alone: still all zeros |
| uh22, uh23 (fix) | Built and run. The scripted aim at the rod did not show a grab in my last shots (the aim was a few pixels off and timing-dependent). **The user then tested by hand with this build and reports Ultrahand works** |

## What is left

- A scripted run that shows the highlight and a grab, for the record: the aim by stick presses is fiddly. A save in front
  of a grabbable object would make it a one-line check.
- The camera's object recognition (issue #4): it should now get full addresses. Check with `HOS_TOTK_PICK_LOG=1` that
  the read-back texel has non-zero low channels, and that the camcrash guard no longer drops targets. The guard stays as
  a safety net.
- Other shaders that load a 64- or 128-bit value from local memory into their address register were wrong in the same
  way, in any game. Anything that looked odd with local arrays may be fixed by this as well.
