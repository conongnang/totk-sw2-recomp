# Branch fix/depthground: the Depths ground drawn as a void (issue #9)

Written 2026-12-10.

## The report

GitHub issue #9 (RX 9070 16 GB, 4K): after a teleport to a Lightroot in the Depths, the grass draws but the ground is a
black void, with grass tufts and pebbles floating over it. Link still walks on it, so collision is fine.

## Reproduced

The Depths save is the oldest slot of the test save from before the Lookout Landing save
(`work\saves\totk-current-before-lookout-2026-12-04`, slot_01, "Central Hyrule Depths"), copied into a throwaway profile
`work\profile-depths`. From the title: `30:A,33:DOWN/300,34:DOWN/300,35:DOWN/300,36:DOWN/300,37:DOWN/300,39:A,41.5:A,44:A`
with `-FastUntil 1250` (Continue, five DOWNs to the oldest slot, Load). The first A must land after the title takes
input: with a cold program cache (`LONGSHOT_SHADER_STORE=0`) the title is later, and an earlier script's DOWNs walked
the title menu to ZELDA NOTES ("Connecting...", which hangs there). Keep the first A at 30 s or later.

Run dg-1 (main 1401b35c2 built in this worktree, RX 9070 XT, 2560x1440): the ground black under the grass, as reported.

## Cause

The Depths terrain's vertex stages pull their vertices from memory (programs c77578b3eaadee11, 3472252b98eef53e,
ccd8b786bd77bfda, db55d4ddb11bab5a, d243e0354e7cd57d, 333efae47de4ad24: the ones that sample the two 1024x1024x121 terrain
material arrays). The address is c6's 64-bit pointer plus 32-bit offsets read from c16:

    low  = c6.lo + (c16[0] + vertex_index * 4)      (and c16[0x10] + i * 8 for the second stream)
    high = c6.hi + carry

The storage buffer pass (`gpu/vk/eden/shader_recompiler/ir_opt/global_memory_to_storage_buffer_pass.cpp`) runs the
legacy search for graphics stages (`GmLegacyFor` is true by default, so `info.pairing` is off): `Track`'s breadth-first
search visits the right-most addend first and met the offset word c16[0] before c6's word, and took the offset for the
buffer's base. The draw then bound c16's words, 0xe8000000e4000 (`RX_VK_DRAW_STATS_PROGS` log: `#0[0] c16+0 ->
0xe8000000e4000 ... (bound NO)`, `#1[0] c16+0x10 -> 0x6c00000064000 (bound NO)`), no buffer, every vertex read 0 and
every terrain draw collapsed. What was left of the ground is one coarse base draw (program 28c543774d1b1af2, 600
indices, no texture, its albedo a constant from c11), with nothing lighting it: the void.

Frame dumps show it: the terrain material passes (16 passes of c77578b3 and the others) change neither the depth nor
the normals (`RX_VK_DUMP` statistics identical before and after each); 28c54377 alone writes the ground's G-buffer.

This is TotK Recomp's 05f3643 seen from the other side: there the address was never read from the user uniform block;
here the inline uniform updates are read (`stage_cbuf_word`, `ub_read`), but the translator named the wrong word.

## The fix

`PreferPairedPointer` (same file, 694d0ab7a): after the legacy search, its base is checked against the address's high
half. A 64-bit pointer's low word is summed into the low half and its next word into the high half. When the search's
word is not such a pointer and exactly one other summed word is, that word is the base; otherwise the search's result
stands (no word pairs, two pair, or a c1 word, which is an offset). Any game, not gated: the search's base was wrong
for any program built this way. The translator stamp changes, so the shader store and pipeline libraries are made again
at the next build (about 4 minutes with the library warm).

After it: `#0[0] c6+0 -> 0x10146f9000 ... (bound yes)` (the two streams are one buffer now).

Test: `tests/test_storage_buffer_paired.py` (cuts Track, ForEachSummedWord, CbufWord and PreferPairedPointer from the
source, builds the terrain's address in a stand-in IR: Track alone takes c16+0, the fix c6+0; a paired base, no pair, two
pairs and a c1 word keep the search's result). On main it stops at the missing function.

## Runs

| Run | What it showed |
|---|---|
| dg-1 | reproduced: black ground, floating grass and pebbles |
| dg-dump, dg-dump2 | frame dumps: the ground's G-buffer from 28c54377 alone (albedo 0.106 grey, flat normal); `RX_VK_DUMP_EACH` showed 28c54377 is the only draw that writes it |
| dg-ir2..4 | Eden IR of the terrain programs, the lighting classification (2e0a30a5) and light programs |
| dg-stats | `RX_VK_DRAW_STATS_PROGS`: the terrain's storage buffers at c16+0 and c16+0x10, not bound |
| dg-fix1 | with the fix: the Depths ground textured and lit (path, roots, pebbles, the Gloom's red), stable over the last 1,000 presents |
| dg-surface | Lookout Landing from the pristine test save with the fix: drawn right, no fatal |

`tests/run_all.py --changed main`: 10 passed, 0 failed, 3 skipped (the cmake fixtures, Linux only).

## Ruled out on the way

- **Depth EQUAL rounding in the deferred lighting's material classification** (2e0a30a5 writes a class depth into a D16
  target; the light programs draw quads at the class's depth with EQUAL). A run with D16 mapped to D32F seemed to light
  the ground, but an A/B with the same input (dg-ab32) showed the ground black there too: what looked lit was drifting
  fog. A Vulkan probe on this RX 9070 XT (driver 0x8001a0, scratch only) found EQUAL exact between a fragment-written and
  a rasterized depth in D16 at 256x4 and 2560x1440.
- Graphics pipeline libraries (`RX_VK_GPL=0`): the ground black as before.
- No depth bias on the light quads.
- A bad dump or a missing texture (asked in chat): the terrain programs' textures were bound; their geometry was empty.
- TotK Recomp's 05f3643 lead (the address in a user uniform block, updated inline before every draw): this fork already
  reads such words through the stream's inline updates; the translator had named the wrong word.

## Left

- Why AMD only, and why the Depths looked right on 2026-12-04 (fix/world's world-2): the pass and its legacy search
  are the same for every vendor and have not changed since then. Either NVIDIA players see it too and have not said so,
  or the world-2 picture was the same coarse base layer with more light. Not checked on NVIDIA (none here).
- (Fixed 2026-12-22, below.) c6+8, read as the buffer's size, is not a size (0x10301f59 here): the block holds a bare pointer, as TotK Recomp says
  ("the block has no size field"). The binding was made anyway; a bare-pointer rule (bound to the pool's end) would be
  sounder.
- The coarse base draw's constant albedo and the classification lighting were not looked at further: with the terrain
  drawn they are covered.
- A teleport to a Lightroot (the report's path) was not scripted; loading a save in the Depths shows the same draws.

## Black again after a play on the surface (2026-12-22)

Reported on v0.4.2 (RX 9070 XT, Linux): the ground black, plants floating over it, after running about on the surface and
then going down; right again when the save made there was loaded from the title, but for a moment at the start.

**Cause**: c6+8, the word after the bare pointer, is read as the size: 0x10301ed9, 259 MB. A range is bound only where one
of the game's memory pools holds all of it (`pool_lookup`), so the terrain drew where the pool went on that far and read
zeros where the game's heap had put the vertices in a smaller pool. The log says so:
`storage buffer NOT bound (reads zeros): program 2368a4dfdbe6ac63 stage 0 c6+0 addr 0x101eba1000 size 0x10301ed9`. Not new:
v0.4.1 shows the same black ground with the same steps.

**Fix**: a single read-only storage buffer of 1 MB or more ends with its pool (`gpu/vk/storage_range.h`, `vk_draw.cpp`).
`RX_VK_SSBO_POOL_END=0`: as before. Any game: such a range was bound to nothing. Test: `tests/test_storage_range.py`.

**Repro**: a surface slot, then the Depths slot from the System menu's Load list. `HOS_INPUT_FRAME_CLOCK=1 HOS_FPS_MAX=60`,
`16:A,18:DOWN/300,19:DOWN/300,21:A,24:A,45:PLUS`, R ten times 0.6 s apart from 46, `53.5:DOWN,55:A,58:A,60:UP,61.5:A`.

| Run | Refused bindings logged (at most 40) | The ground on arrival |
|---|---|---|
| old1 (v0.4.1) | 40 | black |
| off1 (the fixed build, `RX_VK_SSBO_POOL_END=0`) | 40 | black for the first seconds |
| fix1 | 0 | drawn from the first frame |

Not checked: a long play down a chasm by hand, Windows, NVIDIA.
