"""TotK NS2E's release pipeline list: the pipelines this port's own play recorded (the builder's played store, the game
folders' own state lists, the pipeline tour's), merged into one file a release carries, as TotK Recomp's release carries
its shader list from outside its repository. The list is never committed (AGENTS.md: nothing made from the game in git):
the maintainer uploads it as an asset of the GitHub release `pipeline-states`, and scripts/release_github.py puts it in
the release's tree as assets/pipeline_states/<BUILD>/tour.bin.xz (with its note tour.md), which longshot-builder ships
first in the game folder's longshot_pipeline_states_shipped.bin (build-assets' pipelines.rs gather_with). The setup's
shader preparation notes and builds those pipelines before the first start's title, the title's first.

    python -I scripts/totk_pipeline_list.py make [--out <folder>] [<list>...]
        the list from <list>... (default: every list this checkout's work folders hold, DEFAULT_SOURCES), merged in the
        order given, each pipeline once, checked (check below), as <folder>/LIST and <folder>/NOTE (default work/release-list)
    python -I scripts/totk_pipeline_list.py check <list>
        a list the release may carry: whole, version 2, records only (keys, formats and draw state, CONTENT below)

The maintainer's upload, after `make` (gh, signed in to the repository):

    gh release create pipeline-states --repo conongnang/totk-sw2-recomp --title "Pipeline list" \
        --notes "TotK NS2E's pipeline list (keys and draw state, no game data), carried by each release" --prerelease \
        work/release-list/totk-pipeline-states.bin.xz work/release-list/totk-pipeline-states.md
    gh release upload pipeline-states --repo conongnang/totk-sw2-recomp --clobber \
        work/release-list/totk-pipeline-states.bin.xz work/release-list/totk-pipeline-states.md   (a later list)

CONTENT: what a version 2 record is (scripts/pipeline_states.py's layout, 552 bytes): the stages' code keys (u64 hashes of
the game's shaders: no shader byte), the program variant's hash, the mesh flag, topology, target count, sample count, depth
flag and NVN formats, the NVN colour and view formats, the blend words, the vertex formats, strides and divisors, the blend
enables, channel mask, polygon mode, depth clamp, alpha to coverage, and the texture answers the translation took (stage,
descriptor, image, type: small numbers); or a compute program's code key alone. `check` refuses a record any of whose
counted or flag fields is out of the range the game writes, so nothing but such records can be in the file.
"""
import argparse
import glob
import hashlib
import os
import struct
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))   # (python -I leaves the script's folder off the path; after the standard library: scripts/re.py)
import pipeline_states as ps  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = "6fc84352f8ff2990"   # (TotK NS2E 1.4.3's main build id, its first 16 hex digits: the builder's store and the tree's folder)
LIST = "totk-pipeline-states.bin.xz"
NOTE = "totk-pipeline-states.md"
TAG = "pipeline-states"   # (the GitHub release whose assets are the list and its note)
MOST_BYTES = 64 << 20     # (unpacked: 120,000 pipelines; TotK's play recorded about 5,000 by 2026-12-07)


def default_sources(root=ROOT):
    """The lists this checkout and its worktrees' work folders hold, the builder stores first (what every build gathered),
    then the game folders' own and the tours' kept copies"""
    import subprocess
    try:   # (the main checkout: the git common folder's parent; worktrees beside it in totk-sw2-wt\)
        common = subprocess.run(["git", "-C", root, "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                capture_output=True, text=True, check=True).stdout.strip()
        main = os.path.dirname(common)
    except (OSError, subprocess.CalledProcessError):
        main = root
    homes = list(dict.fromkeys(os.path.normcase(os.path.abspath(h)) for h in
                               [main, root] + sorted(glob.glob(os.path.join(os.path.dirname(main), "totk-sw2-wt", "*")))))
    found = []
    for h in homes:
        w = os.path.join(h, "work")
        found += sorted(glob.glob(os.path.join(w, "localappdata", "*", "cache", "longshot-builder", "pipeline_states", BUILD,
                                               "played.bin")))
    for h in homes:
        w = os.path.join(h, "work")
        found += [p for p in (os.path.join(w, "game", "cache", "longshot_pipeline_states.bin"),
                              os.path.join(w, "pipeline-tour", "longshot_pipeline_states.bin")) if os.path.isfile(p)]
    return found


# (offset, name, the values the game writes): the counted and flag fields of a version 2 graphics record
_FIELDS = [(40, "mesh", range(2)), (44, "topology", range(11)), (48, "targets", range(9)),
           (52, "samples", (1, 2, 4, 8, 16, 32, 64)), (56, "has depth", range(2)), (256, "attributes", range(17)),
           (400, "depth clamp", range(2)), (404, "alpha to coverage", range(2)), (408, "answers", range(25)),
           (412, "questions", range(33)), (548, "pad", (0,))]


def check_record(r, i, path):
    """A version 2 record as the game writes one, or the reason it is not"""
    if len(r) != ps.SIZE2:
        return "%s: record %d is a version 1 record (make the list from version 2 lists)" % (path, i)
    k = ps.kind(r)
    if k == ps.COMPUTE:
        key = struct.unpack_from("<Q", r, 0)[0]
        return None if key and r == ps.compute_record(key) else "%s: record %d: a compute record with more than its key" % (path, i)
    if k:
        return "%s: record %d is of kind %d" % (path, i, k)
    code = struct.unpack_from("<4Q", r, 0)
    if not code[0] and not code[1]:
        return "%s: record %d names no vertex, mesh or fragment stage" % (path, i)
    for at, name, ok in _FIELDS:
        v = struct.unpack_from("<I", r, at)[0]
        if v not in ok:
            return "%s: record %d: %s is %d, not a value the game writes" % (path, i, name, v)
    return None


def check(path_or_data, what="list"):
    """The records of a list a release may carry: an xz file of a whole version 2 list, no more than MOST_BYTES unpacked,
    every record as the game writes it (check_record), each once, no more compute programs than COMPUTE_MOST. Raises
    SystemExit with the reason"""
    if isinstance(path_or_data, (bytes, bytearray)):
        data = bytes(path_or_data)
        if data[:6] == ps.XZ_MAGIC:
            import lzma
            un = lzma.LZMADecompressor(format=lzma.FORMAT_XZ)
            try:
                data = un.decompress(data, max_length=MOST_BYTES + 1)
            except lzma.LZMAError as e:
                raise SystemExit("%s: a damaged xz file (%s)" % (what, e))
            if len(data) > MOST_BYTES or not un.eof or un.unused_data:
                raise SystemExit("%s: more than a list holds, or a damaged xz file" % what)
    else:
        what = path_or_data
        data = ps.load(path_or_data, MOST_BYTES)
    if data[:8] != ps.MAGIC2:
        raise SystemExit("%s: not a version 2 pipeline state list" % what)
    recs = ps.parse(data, what, strict=True)
    if not recs:
        raise SystemExit("%s holds no pipelines" % what)
    for i, r in enumerate(recs):
        why = check_record(r, i, what)
        if why:
            raise SystemExit(why)
    if len(set(recs)) != len(recs):
        raise SystemExit("%s: a pipeline is in it twice" % what)
    computes = len(ps.compute_keys(recs))
    if computes > ps.COMPUTE_MOST:
        raise SystemExit("%s: %d compute programs, more than a shipped list may name (%d)" % (what, computes, ps.COMPUTE_MOST))
    return recs


def merge(paths):
    """The lists' records, version 2, each once, in the order first seen; a list that does not read is left out with a line"""
    lists = []
    for p in paths:
        try:
            lists.append(ps.read(p))
        except (SystemExit, OSError) as e:
            print("left out: %s" % e, file=sys.stderr)
    converted, lost = ps.as_v2(lists, force=True)
    if lost:
        print("%d version 1 pipelines could not be converted: left out" % lost, file=sys.stderr)
    recs = ps.unique(converted)
    # (only records as the game writes them: a damaged one in a game folder's list is left out, not shipped)
    good = [r for i, r in enumerate(recs) if not check_record(r, i, "merged")]
    if len(good) != len(recs):
        print("%d records not as the game writes them: left out" % (len(recs) - len(good)), file=sys.stderr)
    return good


def note_text(recs, data, sources):
    counts = {"graphics": 0, "mesh": 0, "compute": 0}
    programs = set()
    for r in recs:
        if ps.kind(r) == ps.COMPUTE:
            counts["compute"] += 1
            continue
        counts["mesh" if struct.unpack_from("<I", r, 40)[0] else "graphics"] += 1
        programs.add(r[:40])
    lines = ["# TotK NS2E's pipeline list", "",
             "The pipelines this port's renderer made while the game was played on the maintainer's PC (recorded play and the",
             "pipeline tour), merged by scripts/totk_pipeline_list.py. Keys and draw state only: each record holds the hashes",
             "of a pipeline's shaders and program variant, its target, vertex and draw state, or a compute program's hash. No",
             "shader code and no other bytes of the game; a player's build turns the hashes back into shaders from their own",
             "dump's shader list.", "",
             "- Game build: %s (TotK NS2E 1.4.3)" % BUILD,
             "- Pipelines: %d (%d graphics, %d mesh, %d compute programs), %d program variants" % (
                 len(recs), counts["graphics"], counts["mesh"], counts["compute"], len(programs)),
             "- Unpacked: %d bytes (version 2, %d-byte records)" % (12 + ps.SIZE2 * len(recs), ps.SIZE2),
             "- SHA-256 of %s: %s" % (LIST, hashlib.sha256(data).hexdigest()),
             "- Sources: %d lists" % len(sources)]
    return "\n".join(lines) + "\n"


def cmd_make(a):
    sources = a.lists or default_sources()
    if not sources:
        raise SystemExit("no lists found: play or run the pipeline tour first, or name the lists")
    recs = merge(sources)
    data = ps.compress(ps.pack(recs))
    check(data, "the merged list")
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, LIST), "wb") as f:
        f.write(data)
    with open(os.path.join(a.out, NOTE), "w", encoding="utf-8", newline="\n") as f:
        f.write(note_text(recs, data, sources))
    print("%s: %d pipelines from %d lists, %d bytes" % (os.path.join(a.out, LIST), len(recs), len(sources), len(data)))
    return 0


def cmd_check(a):
    recs = check(a.list)
    print("%s: %d pipelines, a list a release may carry" % (a.list, len(recs)))
    return 0


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="command", required=True)
    m = sub.add_parser("make")
    m.add_argument("--out", default=os.path.join(ROOT, "work", "release-list"))
    m.add_argument("lists", nargs="*")
    c = sub.add_parser("check")
    c.add_argument("list")
    a = p.parse_args(argv)
    return cmd_make(a) if a.command == "make" else cmd_check(a)


if __name__ == "__main__":
    sys.exit(main())
