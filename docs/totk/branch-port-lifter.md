# port-lifter: jump tables cut short at the function's end (2026-12-24)

From Longshot `580b7121e`, one part of it. **Taken: an entry that points at the function's end is skipped, not taken as the
table's end** (`builder/crates/cfg/src/table.rs`, five lines of code). The rest of that commit is left out, below.

## The fault

clang points the values it knows a switch's index never has at the function's end, an empty block there. The search stopped
at such an entry, and the cases after it were not in the lifted switch: reached in play, one stops the game at an indirect
jump to no function. TotK's main module (`6fc84352`) has four such tables. Each is indexed by a kind less 5, with no range
check; each has five bytes, the second the function's end:

| BR | Function | Cases before | Cases now | True |
|---|---|---|---|---|
| 0x8010dfd4 | 0x8010def8 | 1 | 7 | 4 (of 5 entries) |
| 0x8010f030 | 0x8010ef84 | 1 | 4 | 4 |
| 0x8010f144 | 0x8010f068 | 1 | 12 | 4 |
| 0x8010f358 | 0x8010f27c | 1 | 7 | 4 |

Kinds 7, 8 and 9 had no case. Kind 6 still has none, as in the game's own code. More cases than the true ones come from
reading on past a table with no bound, until an entry leaves the function: the switch has a target too many, never one too
few. Whether the game's data holds those kinds there is not known.

## The comparison

Every table of all four modules, on the image `dev image` makes from the dump: 3,228 before and after (rtld 3, main 2,441,
subsdk0 89, sdk 695), none lost, none new.

- **Eight tables changed, none got smaller.** The four above, and four that were read past their true end already and now go
  a little further, over an entry that happens to give the function's end: 0x80077650 (8 to 22, true 5), 0x8039c574 (9 to 10,
  true 8), 0x82024e38 (14 to 15, true 14), 0x828a5fe8 (28 to 53, true 6). Those gain nothing and lose nothing.
- 277,038 functions before and after; six differ (the eight tables' own), 29 instructions more in all, none fewer.
- **What is true** was read a second way: a forward pass over `llvm-objdump`'s text that follows which values each index may
  have (the lifter searches backwards, with its own decoder), and where the next table starts. It bounds 2,895 tables by their
  own checks. The rest were settled by the check right before the load, by the next table's start, or by hand. Of all 3,228,
  only the four above were short before, and none is now. (It is a check, not a proof: a few dozen rest on reading the
  instructions before them.)

## Why not the whole of `580b7121e`

It was applied (its conflicts are only with this fork's two own fixes in `table.rs`), built and compared the same way:

- It finds the same four tables short and no other.
- It changes 305 tables. 199 get smaller, and rightly: none of them lost a case that the second reading says it needs. But what
  goes is only targets too many, which do no harm.
- 106 get longer, most of them from exactly right to read past their end: the old search took the window's last check for
  the bound where the new one cannot prove it.
- 278 of 385 lifted units differ (73 % of the lift's estimated compile cost), against 3 (0.9 %) for this change.

So here it is a near-full rebuild for every player, and a new way to find bounds that could be wrong the dangerous way, for
nothing the game can reach. It would be right to take it for a game whose tables are not checked one by one.

## Checks

- Two tests in `builder/crates/cfg/tests/discovery.rs`, both failing before (`[1020]` for `[1020, 1028, ...]`): the upstream one
  with a range check, and the game's form, with none.
- What an update costs, measured by building with the old lifter and the new one into one game folder: the lift once more (20 s
  here, whatever changed in the lifter) and 3 of the 907 units compiled (10 s here); 32 s in all, 4 min 42 s for a build from
  nothing.
- `tests/test_lifter.py` (formatting, clippy, the workspace's tests) and `tests/test_longshot_builder.py` pass;
  `tests/test_lifter_semantics.py` was skipped (no unicorn on this PC). `run_all.py --changed main` picks no check for these
  files, so they were named. The game builds (`totk_build.ps1 -Builder -NoPrepare`).

**Not proven:** that a player ever met the fault, or that the restored cases run right: no run of the game was made, and none
shows it unless its data uses kinds 7 to 9 there. The comparison is of TotK alone.
