"""tests/run_all.py gives its checks the checkout's own clang (tools/llvm, mise run tools) as clang and clang++ on Linux, where
the PATH has none: the C++ checks fell back to g++, which refuses code the game's compiler takes, or did not start at all.

A copy of run_all.py runs in a scratch repository with a stand-in tools/llvm/bin/clang and one check that writes down the
clang and clang++ it finds: the stand-in's where the PATH has none, the PATH's own where it has them, and none where the
checkout has no clang either.

python -I -B tests/test_run_all_clang.py
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

RUN_ALL_SKIP = {"windows": "Linux's links to tools/llvm: Windows builds with llvm-mingw (tests/test_run_all_mingw.py)"}

ROOT = Path(__file__).resolve().parents[1]
PROBE = '''import json, os, shutil
found = {n: os.path.realpath(shutil.which(n) or "") if shutil.which(n) else None for n in ("clang", "clang++")}
open(os.environ["CLANG_PROBE_OUT"], "w", encoding="utf-8").write(json.dumps(found))
'''


def program(path):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\nexit 1\n", encoding="utf-8")
    path.chmod(0o755)
    return str(path.resolve())


class CheckoutsClang(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.bin = self.tmp / "path"
        self.bin.mkdir()
        (self.tmp / "tests").mkdir()
        for name in ("run_all.py", "compiler_command.py"):   # (run_all.py imports the other)
            shutil.copy(ROOT / "tests" / name, self.tmp / "tests" / name)
        (self.tmp / "tests" / "test_probe.py").write_text(PROBE, encoding="utf-8")

    def seen(self):
        out = self.tmp / "seen.json"
        env = {k: v for k, v in os.environ.items() if not k.startswith(("PYTHON", "GITHUB_")) and k not in ("CC", "CXX", "CLANG")}
        env.update(CLANG_PROBE_OUT=str(out), PATH=str(self.bin))
        r = subprocess.run([sys.executable, "-I", "-B", str(self.tmp / "tests" / "run_all.py"), "--jobs", "1", "--exact",
                            "tests/test_probe.py"], cwd=self.tmp, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        self.assertEqual(r.returncode, 0, r.stdout.decode("utf-8", "replace"))
        return json.loads(out.read_text(encoding="utf-8"))

    def test_the_checkouts_where_the_path_has_none(self):
        clang = program(self.tmp / "tools" / "llvm" / "bin" / "clang")
        for _ in range(2):   # (the second run finds the first one's links)
            self.assertEqual(self.seen(), {"clang": clang, "clang++": clang})

    def test_the_paths_own_wins(self):
        program(self.tmp / "tools" / "llvm" / "bin" / "clang")
        mine = {name: program(self.bin / name) for name in ("clang", "clang++")}
        self.assertEqual(self.seen(), mine)

    def test_none_anywhere(self):
        self.assertEqual(self.seen(), {"clang": None, "clang++": None})


if __name__ == "__main__":
    unittest.main()
