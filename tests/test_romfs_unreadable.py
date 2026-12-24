"""The game's file that a drive cannot read (Longshot 8699dba8f): said in the log with its place and the system's error, and
to the player once, with no game.

The .nup is read in place while the game plays. A read that failed was handed to the game as an error with no line in the
log, and the game then waited for good on a black, white or loading screen. host/romfs.c and host/romfs_index.c are built as
they are with the part of host/nn_fs.c that says it, over a made-up .nup with a real refused read (another handle's lock).
Each mutant takes one part out and must fail. Windows only: the refusal is Windows' own.

python -I -B tests/test_romfs_unreadable.py [--cc clang --cxx clang++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import between   # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}", "--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]
MUTANTS = [
    ("romfs_index.c", "if (got < 0) hos_romfs_unreadable(off + read, n - read, error);", ";"),
    ("romfs.c", "if (whole && !ok) hos_romfs_unreadable(", "if (0) hos_romfs_unreadable("),
    ("unreadable.inc", "InterlockedCompareExchange(&told, 1, 0)", "told"),
    ("unreadable.inc", "return n <= 8 || (n & 255) == 0;", "return n > 0;"),
    ("unreadable.inc", 'env_on("HOS_HEADLESS")', "0"),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    if sys.platform != "win32":
        print("SKIP: the refused read is Windows' own")
        return
    host = ROOT / "host"
    nn_fs = (host / "nn_fs.c").read_text(encoding="utf-8")
    sources = {name: (host / name).read_text(encoding="utf-8") for name in ("romfs.c", "romfs_index.c")}
    sources["unreadable.inc"] = between(nn_fs, "enum { FAULT_OURS, FAULT_DRIVE", "/* ---- mounts ---")
    for mutant in [None] + MUTANTS:
        with tempfile.TemporaryDirectory(prefix="romfs-unreadable-") as tmp:
            tmp = Path(tmp)
            for name, text in sources.items():
                if mutant and mutant[0] == name:
                    if mutant[1] not in text:
                        raise SystemExit("FAIL: %s no longer holds %r: update this check" % (name, mutant[1]))
                    text = text.replace(mutant[1], mutant[2])
                (tmp / name).write_text(text, encoding="utf-8")
            built = [[args.cc, "-O1", "-c", "-I", str(host), str(tmp / name), "-o", str(tmp / (name + ".o"))]
                     for name in ("romfs.c", "romfs_index.c")]
            built.append([args.cxx, "-std=c++20", "-O1", "-Wall", "-I", str(tmp), "-I", str(ROOT / "tests"), "-I", str(host),
                          str(ROOT / "tests/romfs_unreadable_test.cpp"), str(tmp / "romfs.c.o"), str(tmp / "romfs_index.c.o"),
                          "-o", str(tmp / "fixture.exe")])
            for command in built:
                r = subprocess.run(command, capture_output=True, text=True, timeout=120)
                if r.returncode:
                    raise SystemExit("the fixture did not build:\n" + r.stdout + r.stderr)
            run = tmp / "run"
            run.mkdir()
            r = subprocess.run([str(tmp / "fixture.exe")], cwd=run, capture_output=True, text=True, timeout=60)
            if bool(r.returncode) != bool(mutant):
                raise SystemExit("FAIL%s\n%s" % (": passes with %r taken out" % mutant[1] if mutant else "", r.stdout + r.stderr))
    print("PASS: a read of the game's file that fails is in the log with its place and reason, and told to the player once")


if __name__ == "__main__":
    main()
