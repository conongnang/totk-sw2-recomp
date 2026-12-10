# Branch fix/guards: TotK Recomp's crash guards on the Switch 2 build

Batch 1 of [recomp-audit.md](recomp-audit.md) (gap ranks 1 and 2): the two random crashes that TotK Recomp guards on
Switch 1 and that this port did not. Branch `fix/guards` from main f588494a7, worktree `D:\git\totk-sw2-wt\guards`.
Written 2026-12-10.

## What TotK Recomp guards

- **Sets `optref` and `ability`** (`recomp/patches-v143.txt`, `runtime/ov_ability.c`; Switch 1 1.4.3 main+0x1bd0138).
  While Recall or Ultrahand picks its target, the function loads the result holder from its owner
  (`ldr x8, [x19, #0x6b0]`), tests it for null only, loads the target actor (`ldr x21, [x8]`), links it (main+0x155ec),
  reads `[[actor+0x228]+0xb0]` and takes a reference on that (a `cas` on its +0x90). Players' reports: the holder all
  ones after minutes to hours of play (TotK Recomp #1005; MacNativeGames saw 0xffff0000ffffffff at a save load), or a
  reused holder whose actor points anywhere: a crash reading 0xffffffffffffffff. UltraTears found the class.
- **Set `report`** (after Weeping of the Empire's reportguard, their #52 and #73: crashes while using Ultrahand and
  aiming; 1.4.3 main+0xa22d8, 0xa2310). gsys::ModelScene::calcGPU_'s inlined per-object loop follows an object's report
  handle h (int16 at obj+0x98 + 2 * side) and then the u32 n from row 2h to row 2n, with no bound: WoE's crash had n the
  float 0.05, a read 32 GB past the rows.

## The Switch 2 code

Both functions are the same code in the Switch 2 main, found by shape (`work\s1\main143.bin` beside the build's
`image.bin`, the branch tools' `dis.sh` and `callers.py`):

| Site | Switch 2 (6fc84352) | Switch 1 1.4.3 | How found |
|---|---|---|---|
| `totk.abilityTarget` | `f_81c69a2c+0x90` = `0x81c69abc`, `ldr x21, [x8]` | `main+0x1bd01c4` in `main+0x1bd0138` | the callers of the link function `f_8018d6ac` (1.4.3's main+0x155ec, branch-camcrash.md) with `mov x2, xzr` after a `ldr xN, [x8]`: 8 of them; `0x81c69ad4`'s function has the same fields (+0x6a0 == 2, +0x6b0, the manager's byte now at +0xde9 for +0xc99) and callees (`f_80aeeabc`: +0x228 then +0xb0; `f_8026d5b0`: the `cas` at +0x90). One `pacibsp` more, so +4 on every offset |
| `totk.reportHandle` | `f_8049a2dc+0x34c` = `0x8049a628`, `ldrsh x1, [x16, x15, lsl #1]` | `main+0xa22c8`, the loop 0xa22bc..0xa234c | 1.4.3's loop bytes occur once in the Switch 2 image (6, 7 and 3 words searched): the loop is `0x8049a61c..0x8049a6ac`, instruction for instruction |

## The fix

`host/totk_guards.c` (MIT copyright line of TotK Recomp kept; a NOTICE.md row), two engine C callbacks on `replace`
sites, TotK's build only:

- **`hos_site_totk_ability_target`** replaces the actor load. The holder all ones is that same load faulting, so one
  site covers both TotK Recomp sets. x21 gets the holder's first word, or 0 (which the game's `cbz x21` skips this
  frame as an empty pick) where the game's own code would fault: the holder negative or not mapped, the actor not
  mapped over +0..+0x22f, a link record it follows (state word +0x24 not 7..11) not writable or in the image, the
  component's +0xb0 not mapped, the reference's +0x90 not writable. Every other word as read; null or tagged unchanged.
- **`hos_site_totk_report_handle`** replaces the handle load. For a handle below -1, a row 2h not mapped, or an n of
  0x8000 or more, it stores -1 into the object's handle (what the game itself does after each use) and gives x1 = -1, so
  the game's own `cmn x1, #1; b.eq` goes to the next object; the coverage is 0 this frame from the game's next store.
  TotK Recomp branches to the same reset.

`HOS_TOTK_GUARDS=0`: both loads as shipped. Logged: each site's first reach, each drop or reset (the first 20, then
powers of two). `HOS_TOTK_GUARDS_POISON=<n>` (a diagnostic): once, from each site's n-th reach, the callback plants
the crash's value (the holder all ones; a live handle's row 2h given WoE's n, the float 0.05), so a run shows the
guard catch it.

Also on the branch: `site_owners.txt` gets `totk.handInput`, which fix/handmouse added without its owner row (`cargo
test -p sites` failed on main for it).

## Tests

`tests/test_totk_guards.py` (game-free; fails before the fix, at the missing rows): both rows (replace, worker, TotK's
build only, the signature's word the load itself), the engine, Rust, C header and owners entries, and the callbacks
over a fake guest memory: all-ones, MacNativeGames' and unmapped holders, a reused holder, unmapped or image link
records, unmapped components and references, an actor running past mapped memory give 0; live, null and tagged words
as read; handles below -1, WoE's n, 0x8000 and a row past mapped memory reset to -1; 0x7fff, a good handle and -1 as
read; `HOS_TOTK_GUARDS=0` and another game the game's loads. `cargo test -p sites` passes (with the owners row).

## Build and runs

Built in the worktree: `lift: 85 hook sites placed` (main 83); `gen\edits.txt` has `8049a2dc ... site:
totk.reportHandle` and `81c69a2c ... site: totk.abilityTarget`. Runs through main's queue, from the pristine test save
(`profile-totk`, Lookout Landing), fast Continue (`-FastUntil 1250`), `HOS_INPUT_DEVICES=script`, 160-170 s each:

| Run | Input, settings | What it showed |
|---|---|---|
| g1 | Ultrahand at 80 s, slow aim sweeps, A | Ultrahand up ("A Grab" shown), nothing under the crosshair. Neither site reached: the report loop runs only while a model scene has objects waiting on a coverage report (`cbnz w10` before it), and the ability function only once a pick hands over a holder |
| g3 | bow drawn (ZR held) and turned at 72-95 s, lock-on, then Ultrahand; poison 1 | `report handle: first reached` while aiming; the poisoned handle (0x8001) `reset ... (handle negative)`; 105 s more at 60 fps, no fatal |
| g4 | g3 with `HOS_TOTK_GUARDS=0` | no crash: row 2h for 0x8001 is about 1 MB before the rows, mapped heap; the game read it and went on |
| g5 | g3 with the poison as WoE's n | `model scene report handle reset ... (row index out of range): 0 0x3d4ccccd`; 105 s more at 60 fps, no fatal |
| g6b | g5 with `HOS_TOTK_GUARDS=0` | **no crash either**: the read 32.8 GB past the rows lands in guest address space this host reads without a fault, so the game read a zero there and went on |

So in this port the report loop's bad index does not fault where it faulted on Switch 1 (and WoE's Metal port); the
guard keeps the game from acting on garbage rows, and a bad index elsewhere in the space could still land on unmapped
memory. No regression seen: 60 fps with the guards on and off.

## What is left

- **The ability site is not reached in a scripted run**: no run got a target under Ultrahand's crosshair (as in
  branch-ultrahand and branch-handmouse). Check by hand: Ultrahand or Recall on any object with
  `HOS_TOTK_GUARDS_POISON=1`: the log should show `ability target: first reached`, then `ability target dropped ...
  (holder negative)`, and the grab carry on from the next frame. With `HOS_TOTK_GUARDS=0` and the poison the game should
  crash there (a read at guest -1), which is TotK Recomp's #1005.
- A save in front of a grabbable object would make that a script.
