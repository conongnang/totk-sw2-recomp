"""A throwaway mod that adds rows to TotK's actor tables, to see how many the game takes at its start (issue 22).

    python -I scripts/totk_rsdb_rows.py work/rsdb-rows [--rows 165] [--table ActorInfo] [--table GameActorInfo]
                                        [--from Obj_ArmorSpike_A] [--prefix ZzRsdb]

It writes a mod folder with a "rows" patch for each table (docs/modding/files.md, "Rows of a table"): the port copies the
row --from of the player's own table under each new name at the start, puts it in at its sorted place and raises the size
table's entry. So the folder holds names and nothing of the game's; nothing places the new actors. A run takes it with
LONGSHOT_DEV_MODS=<the folder>, beside whatever mods its profile has.

With the game's own RSDB heap (HOS_TOTK_RSDB_HEAP=0) the reporter's 100 rows started and 115 did not: a write to guest
address 0 from 0x80366de0, under 0x8099d28c. With the heap grown (host/totk_heap.c) 165 should start, and thousands.
"""
import argparse
import json
from pathlib import Path
import sys

VERSION = "143"   # (the tables' number in the game's file names: 1.4.3)


def patch(table, rows, source, prefix):
    """The patch file for `table`: `rows` copies of `source`, their names in order"""
    return {"target": f"RSDB/{table}.Product.{VERSION}.rstbl.byml.zs",
            "description": f"{rows} copies of {source} (issue 22)",
            "rows": [{"op": "add", "key": f"{prefix}_{i:05d}", "from": source} for i in range(rows)]}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=Path, help="the mod folder to write (under work/)")
    parser.add_argument("--rows", type=int, default=165)
    parser.add_argument("--table", action="append", help="a table whose rows are named by __RowId (ActorInfo)")
    parser.add_argument("--from", dest="source", default="Obj_ArmorSpike_A", help="the row copied")
    parser.add_argument("--prefix", default="ZzRsdb")
    args = parser.parse_args()
    if args.rows < 1:
        sys.exit("--rows: 1 or more")
    patches = args.out / "patches" / "RSDB"
    if args.out.exists() and any(p.name not in ("romfs", "patches") for p in args.out.iterdir()):
        sys.exit(f"{args.out} holds something else: name a folder of its own")
    patches.mkdir(parents=True, exist_ok=True)
    (args.out / "romfs").mkdir(exist_ok=True)   # (what makes it a mod folder)
    for old in patches.glob("*.json"):
        old.unlink()
    for table in dict.fromkeys(args.table or ["ActorInfo"]):
        text = json.dumps(patch(table, args.rows, args.source, args.prefix), indent=1)
        (patches / f"{table}.json").write_text(text + "\n", encoding="utf-8")
        print(f"{table}: {args.rows} rows, {args.prefix}_00000 to {args.prefix}_{args.rows - 1:05d}, copies of {args.source}")
    print(f"LONGSHOT_DEV_MODS={args.out.resolve()}")


if __name__ == "__main__":
    main()
