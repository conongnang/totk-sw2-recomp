# fix/rsdb22: mods that add actors (issue 22, 2026-12-27)

A mod whose `RSDB/ActorInfo` has more than about 15,476 rows (the game's: 15,376) crashed at the start: a write to guest
address 0. Found from the report and the game's code. **No run was made.**

## The cause

The game reads its RSDB tables at the start into one heap of fixed size, and its own rows nearly fill it. The heap is
"RSDB" in `System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs`: 9728 KiB, as on the Switch 1.

| Step | Where |
|---|---|
| Each module's heap: `Heaps/<its name>/Size` KiB of the HeapDef, a `sead::ExpHeap` of that size | `f_809bc7f0`, `f_809bcca0`, `f_8070fa18`; the module's name is "RSDB" (`f_82c6acf8`) |
| The tables one after the other, each given that heap | `f_80c95ec0`, `f_80ae6910`, `f_80ae6bb4` |
| A table's array: rows x record size; no memory gives null and a count of 0 | `f_8099db28` (AttachmentActorInfo: 112 bytes a row) |
| The rows read into it with no look at the null: the first field, `__RowId`, written to address 0 | `f_8099cf90`, `f_8099d26c`, `f_80366de0` |

The report's backtrace (`80366efc 8099d28c 8099d060 8099ce5c 80ae6f38 80ae6af0 80c95f1c`) is that path, so the table that
fails is **AttachmentActorInfo** (1,085 rows, 121,520 bytes), read after ActorInfo, not ActorInfo itself.

What the game's own rows take, a record and an 8-byte pointer each (record sizes read from each table's code):

| Table | Rows | Bytes a row | Bytes |
|---|---|---|---|
| ActorInfo | 15,376 | 240 + 8 | 3,813,248 |
| GameActorInfo | 15,376 | 160 + 8 | 2,583,168 |
| GameAnalyzedEventInfo | 7,262 | 176 + 8 | 1,336,208 |
| EventSetting | 7,263 | 152 + 8 | 1,162,080 |
| PouchActorInfo | 1,762 | 352 + 8 | 634,320 |
| AttachmentActorInfo | 1,085 | 112 + 8 | 130,200 |
| the others | | | about 194,000 |
| **Sum** | | | **about 9,853,000 of 9,961,472** |

About 99 %. An actor more costs 248 bytes, 416 when GameActorInfo has it too.

**Proven** (code, files, the report): the path, the null, the heap and its size, the record sizes and row counts.
**Inferred**: that the heap is full at that moment. The sum leaves about 90 KB, and 115 rows are 28 to 48 KB: some 50 to
75 KB of the heap's use is not accounted for (nested arrays, the Tag table, the list of files loaded ahead). The run below
settles it.

**Ruled out**: the size table (the port raises a grown file's entry by 8 bytes a byte and more; the file loads, the fault
is in reading the rows), a malformed row (the reporter's halves), a limit on the number of rows (none in the readers).

## The change

- `host/totk_heap.c`: the "RSDB" heap gets 4096 KiB more in the HeapDef the port already rewrites, at every picture size:
  room for about 10,000 more actors. The game trims a module's heap to what it used once the module has started
  (`f_809bcca0`, the heap's slot 0x28), so by the code the rest goes back.
- A mod's own HeapDef is now grown in place of the game's; before, it was lost whenever the port rewrote the file.
- `host/totk_distance.c`: with **Draw distance** on, the port served the game's ActorInfo over a mod's, without the actors
  the mod adds. It now lengthens the mod's table.

**Switch**: `HOS_TOTK_RSDB_HEAP=<KiB>` more (4096; 0: the game's own size). `HOS_TOTK_HEAP=0` leaves the whole HeapDef alone.

**A side effect**: the HeapDef is now rewritten at 2560x1440 and below too, where it was the game's own file before.

## Checked

- `tests/test_totk_heap.py`: the heap grown alone and in place, tables cut anywhere, the served file, both switches, a
  mod's HeapDef, another game. Fails with the growth or the mod's copy taken out.
- `tests/test_totk_distance.py`: a mod's table is the one lengthened. Fails without the change.
- `scripts/totk_rsdb_rows.py`'s patches, applied by the port's own `content` crate to the real tables outside the game: 165
  rows added, 15,541 in all, sorted, none twice; also 5,000.

**Not checked**: any of it in the game. More actors may meet another limit later than the start.

## What a run has to show

`scripts/totk_rsdb_rows.py` writes a mod of row patches (names only, nothing of the game's): the port copies a row of the
player's own table 165 times at the start.

    python -I scripts/totk_rsdb_rows.py work\rsdb-rows --table ActorInfo --table GameActorInfo

Then three starts with a throwaway profile and `LONGSHOT_DEV_MODS=<that folder>`:

| Run | Expected |
|---|---|
| `HOS_TOTK_RSDB_HEAP=0` | the report's crash: write to guest 0, `lr 0x80366efc 0x8099d28c 0x8099d060` |
| no switch | the title; `totk: heap: RSDB 9728 -> 13824 KiB` in the log |
| no switch, `HOS_TOTK_DRAW_DISTANCE=150` | the title; `drawn 150 % as far (Draw distance), in a mod's actor table` |

If the first does not crash, the cause above is wrong or the rows never arrived: look for the mod in the log's `mods:` lines.
