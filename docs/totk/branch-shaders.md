# fix/shaders: the shader programs that failed to translate

TotK's own NVN 2 (SM86) programs that Eden's Ampere-to-Maxwell lowering
(`gpu/vk/eden/shader_recompiler/frontend/ampere/lower_to_maxwell.h`) refused: the shader preparation counted 707
failed stages (275 programs by key), and their draws were skipped at `vk_draw.cpp` after "a draw without a program"
(Zelda's torch in the opening among them).

## How to iterate without the game

- `RX_VK_DUMP_FAILED=<folder>` is honoured by the shader preparation too (the sandbox grants the folder: it is in
  `builder/crates/build-core/src/env_own.rs`). A build with preparation dumps every refused program's native code:
  in PowerShell, `$env:RX_VK_DUMP_FAILED = '<worktree>\work\failed'; & .\scripts\totk_build.ps1 -Prepare` (about 1.5
  min of preparation after the build; the build log's `vk: prepared N shader programs (... K failed ...)` line is the
  count). The dump holds each program once (up to 400).
- `python -I scripts/lower_test.py work\failed 3` (Git Bash with `tools/llvm-mingw/bin` and `/c/msys64/ucrt64/bin` on
  PATH) builds `gpu/vk/tests/lower_test.cpp` and lowers every dump offline, grouped by reason and opcode with the
  failing words. That is the whole loop: no GPU, a second per pass.
- The dumps hold the native code only as far as the capture read it (`vk_shader.cpp` `parse_code`). To see the whole
  stage (control section and code area), a local, uncommitted debug write of `ctl` and `area` beside the `.bin` in the
  `RX_VK_DUMP_FAILED` block does it; that is how the BRA below was found. (`RX_VK_DUMP_STAGES` dumps only stages read
  from the game's memory, not the preparation's.)

## What changed (commit feca7fec)

Each was worked out from the dumps' encodings and the code around them, against Mesa NAK's SM70 encoding (the
header's encoding reference) and Eden's Maxwell decoders (the lowering's target):

| Native op | What it is | Lowered to |
|---|---|---|
| `0x310` (183 vertex, 2 fragment) | F2F with an F64 side: F2F.F64.F32 and F2F.F32.F64 (sizes at 75-76 and 84-85) | Maxwell F2F with F64 sizes (Eden's F2F writes a pair) |
| `0x228`/`0xa28`, `0x229`/`0x629`, `0x22b`/`0x62b`/`0xa2b` (behind 0x310) | DMUL, DADD (its second operand in the c slot), DFMA; register pairs and 64-bit constants c[1][...] | Maxwell DMUL, DADD, DFMA (reg, cbuf, cr, rc forms) |
| `0x21a` (21 vertex) | SGXT Rd, Ra, Rb: the width in a register | IMNMX.U32 min(Rb, 32), SHL 8, BFE register form |
| `0xa11` (21 vertex) | LEA Rd, Ra, c[][], s with no carry out (only the carry-out form was taken) | ISCADD alone |
| `0x886` (34 fragment) | @!UPg VOTEU.ANY UPn, Pm: the guard is a uniform predicate (the program writes UP4 with PLOP3 bit 67 just before) | the vote made unguarded, merged into R239 (and URd) with LOP3 under the guard bit, so a false guard keeps them |
| `0xb66` (2 fragment, behind 0x886) | TLD 2D.LZ of R and B (mask 5) into Rd, Rd+1 | TLDS's RGB form (B in R250), B moved after; G and B (mask 6) the same |
| no unconditional EXIT (14 fragment) | the programs were cut short: a `@P0 BRA` with bit 32 set, which the capture read as a misaligned target (0x5f1 bytes) and so as the program's end | bits 32-33 of a BRA are masked off where its target is read (`BranchOffsetHintBits`, lowering and `program_capture.h`); every such BRA goes to a join point just past a BSYNC |

The F64 ones need the device's `shaderFloat64`: `vk_shader.cpp` `host_info()` sets `support_float64 = true` always,
and `vk_main.cpp` enables what the device offers. On a GPU without F64 (Intel Arc) these programs would need Eden's
`LowerFp64ToFp32` (`support_float64 = dev.features.shaderFloat64`); not done here (vk_shader.cpp is not this branch's).

Not stubbed: every op is a real lowering. The negations and absolute values of DADD/DMUL/DFMA, F64-to-F64 F2F and
other modes the game does not use are still refused rather than guessed.

## Checks

- `tests/test_lower_totk_sm86_ops.py`: each op hand-encoded from its fields, the Maxwell words checked, the refused
  modes checked; fails on main. VOTEU's LOP3 table is checked bit by bit (guard true and false).
- `run_all --changed main`: 19 passed, 0 failed, 3 skipped (the cmake fixtures, Linux only).
- Offline: of the 275 refused programs of the first preparation, all 275 lower (the 14 cut ones from their whole code).

## Runs

- Preparation builds (`-Prepare`, `RX_VK_DUMP_FAILED`): before, `prepared 23941 shader programs (... 707 failed ...)`
  (275 programs dumped); with the arithmetic, VOTEU and LEA/SGXT lowerings 19 failed (16 programs: the 14 cut by the
  BRA and 2 that then stopped at TLD mask 5); with all of it, the game's own first start in run `shaders-1` prepared
  `23941 shader programs (44148 new, 0 failed ...)`.
- `shaders-1`, 115 s, `profile-nosave` (saves emptied), `-Shots -ShotEvery 120`: no "a draw without a program" line,
  every frame line `0 skipped`, `45638 programs (0 failed)`, 60 fps after the start. The opening ran later than in
  `v-open` (its first start prepared every program): Zelda's torch is drawn, flame and glow, on the stairs (presents
  2,280) and at the door (3,000); Link holds it at the first gameplay (4,560, hearts and Move / Controls / Camera). No
  garbage in the pictures looked at (1,080, 1,920, 2,280, 3,000, 4,560 of 47).

## What is left, where to look

- Nothing refused by the lowering among TotK's archived programs now. Programs the game makes that are not in the
  archives (none seen) would show as `vk: NVN2 program ... does not lower` in a run's log; `RX_VK_DUMP_FAILED` in the
  run's `-Env` (its shots folder) dumps them for `scripts/lower_test.py`.
- F64 on a GPU without `shaderFloat64` (above): `support_float64` in `vk_shader.cpp` `host_info()`.
- What bit 32 of BRA means exactly (a uniform or divergence hint, as `BRA.U`/`.DIV`) is not known; the target is right
  either way, and the capture still treats a target that is no whole instruction (bits 34-35) as no branch.
- Not checked against a console picture: the F64 material programs' output (the cave walls and stairs look as in
  earlier runs' pictures of other variations).
