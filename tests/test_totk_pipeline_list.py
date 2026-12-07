"""TotK NS2E's release pipeline list (scripts/totk_pipeline_list.py) and its bundling into the release's source
(scripts/release_github.py fetch_pipeline_list, archive_with). Synthetic data only, no game file, no network.

- check takes a whole version 2 list of records as the game writes them, and refuses anything else (a compute record with
  more than its key, a field out of the game's range, a version 1 list, a record twice, bytes after the last record);
- merge keeps each pipeline once in the order first seen, leaving out a list that does not read;
- archive_with adds the list under the archive's top folder and keeps its pax global header (the commit from-source
  checks) and every file it had;
- fetch_pipeline_list ships none for `--pipeline-states none` and for a file that is not a list, and takes a good one.

python -I -B tests/test_totk_pipeline_list.py
"""
import importlib.util
import io
import os
import struct
import sys
import tarfile
import tempfile
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.append(str(ROOT / "scripts"))   # (after the standard library: scripts/re.py)


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


tpl = load("totk_pipeline_list", ROOT / "scripts" / "totk_pipeline_list.py")
ps = sys.modules["pipeline_states"]
rel = load("release_github", ROOT / "scripts" / "release_github.py")


def graphics(code, samples=1, targets=1):
    r = bytearray(ps.SIZE2)
    struct.pack_into("<Q", r, 0, code)
    struct.pack_into("<Q", r, 8, code + 1)
    struct.pack_into("<I", r, 44, 3)   # (triangle list)
    struct.pack_into("<I", r, 48, targets)
    struct.pack_into("<I", r, 52, samples)
    return bytes(r)


def refused(data, why):
    try:
        tpl.check(data, "case")
    except SystemExit as e:
        assert why in str(e), (why, str(e))
        return
    raise AssertionError("taken, but should not be: " + why)


def check_check():
    good = [graphics(1), graphics(2, samples=4), ps.compute_record(9)]
    assert len(tpl.check(ps.compress(ps.pack(good)), "good")) == 3
    assert len(tpl.check(ps.pack(good), "good unpacked")) == 3
    bad_compute = bytearray(ps.compute_record(9))
    bad_compute[100] = 1
    refused(ps.pack([graphics(1), bytes(bad_compute)]), "more than its key")
    refused(ps.pack([graphics(1, samples=3)]), "samples is 3")
    refused(ps.pack([graphics(1, targets=9)]), "targets is 9")
    refused(ps.pack([graphics(1), graphics(1)]), "twice")
    refused(ps.pack([graphics(1)]) + b"\0" * 7, "cut short")
    refused(ps.pack([bytes(ps.SIZE2)]), "names no vertex")
    refused(ps.MAGIC + struct.pack("<I", ps.SIZE) + bytes(ps.SIZE), "not a version 2")
    refused(ps.MAGIC2 + struct.pack("<I", ps.SIZE2), "no pipelines")


def check_merge(d):
    a, b, bad = d / "a.bin", d / "b.bin", d / "bad.bin"
    a.write_bytes(ps.pack([graphics(5), graphics(1)]))
    b.write_bytes(ps.compress(ps.pack([graphics(1), ps.compute_record(7), graphics(3)])))
    bad.write_bytes(b"HKSTATE9junk")
    recs = tpl.merge([str(a), str(bad), str(b)])
    assert [struct.unpack_from("<Q", r, 0)[0] for r in recs] == [5, 1, 7, 3], recs


def make_archive(path, commit):
    with tarfile.open(path, "w:gz", format=tarfile.PAX_FORMAT, pax_headers={"comment": commit}) as t:
        for name, data in [("totk-ns2e/", None), ("totk-ns2e/host/a.c", b"int a;\n"),
                           ("totk-ns2e/assets/", None), ("totk-ns2e/assets/longshot.png", b"png")]:
            i = tarfile.TarInfo(name.rstrip("/") + ("/" if data is None else ""))
            if data is None:
                i.type = tarfile.DIRTYPE
                t.addfile(i)
            else:
                i.size = len(data)
                t.addfile(i, io.BytesIO(data))


def check_archive(d):
    commit = "0123456789abcdef0123456789abcdef01234567"
    src, out = d / "source.tar.gz", d / "source-lists.tar.gz"
    make_archive(src, commit)
    lst = ps.compress(ps.pack([graphics(1)]))
    rel.archive_with(str(src), str(out), {rel.LIST_IN_TREE + "tour.bin.xz": lst, rel.LIST_IN_TREE + "tour.md": b"note"})
    with tarfile.open(out, "r:gz") as t:
        assert t.pax_headers.get("comment") == commit, t.pax_headers
        names = {m.name.rstrip("/"): m for m in t.getmembers()}
        for n in ("totk-ns2e/host/a.c", "totk-ns2e/assets/longshot.png", "totk-ns2e/assets/pipeline_states",
                  "totk-ns2e/assets/pipeline_states/6fc84352f8ff2990"):
            assert n in names, (n, sorted(names))
        got = t.extractfile(names["totk-ns2e/" + rel.LIST_IN_TREE + "tour.bin.xz"]).read()
        assert got == lst
        assert t.extractfile(names["totk-ns2e/host/a.c"]).read() == b"int a;\n"


def check_fetch(d):
    said = []
    rel.say = lambda m: said.append(m)
    a = types.SimpleNamespace(pipeline_states="none", repository="o/r")
    assert rel.fetch_pipeline_list(a, str(d)) is None
    junk = d / "junk.bin.xz"
    junk.write_bytes(b"not a list")
    a.pipeline_states = str(junk)
    assert rel.fetch_pipeline_list(a, str(d)) is None and "WARNING" in said[-1], said
    good = d / "good.bin.xz"
    good.write_bytes(ps.compress(ps.pack([graphics(1), graphics(2)])))
    a.pipeline_states = str(good)
    got = rel.fetch_pipeline_list(a, str(d))
    assert got and os.path.samefile(got[0], good) and got[1] is None, got


def main():
    check_check()
    with tempfile.TemporaryDirectory() as t:
        d = Path(t)
        check_merge(d)
        check_archive(d)
        check_fetch(d)
    print("totk pipeline list: ok")


if __name__ == "__main__":
    main()
