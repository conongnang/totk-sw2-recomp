"""The play time file (host/playtime.c): what reads as a total, what it writes, and that it writes by replacing.

hos_playtime_parse and hos_playtime_format are compiled as they are in the source and fed hand-made texts: a total with
and without a line end and a byte order mark reads; a damaged file (no number, other text after it, a total past a
hundred years) does not, so the counter keeps it aside and never writes over a total it could not read. The write goes
to a temporary file first and replaces the old one, so a cut write never leaves half a file.
python -I -B tests/test_playtime.py   (needs a C compiler)
"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r"""
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define TOTAL_CAP_S (100ull * 365 * 24 * 3600)
/* CUT */
static int reads(const char *s, uint64_t want) {
    uint64_t v = 12345;
    const int ok = hos_playtime_parse(s, strlen(s), &v);
    if (want == UINT64_MAX) return !ok;
    return ok && v == want;
}
int main(void) {
    int fails = 0;
    struct { const char *text; uint64_t want; } cases[] = {
        {"total_seconds 0", 0},
        {"total_seconds 3600\n", 3600},
        {"total_seconds 42\r\n", 42},
        {"\xEF\xBB\xBFtotal_seconds 7\n", 7},
        {"total_seconds 3153600000", 3153600000ull},
        {"total_seconds 3153600001", UINT64_MAX},
        {"total_seconds 99999999999999999999999", UINT64_MAX},
        {"total_seconds ", UINT64_MAX},
        {"total_seconds 12 more", UINT64_MAX},
        {"total_seconds -3", UINT64_MAX},
        {"seconds 12", UINT64_MAX},
        {"", UINT64_MAX},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++)
        if (!reads(cases[i].text, cases[i].want)) printf("FAIL case %zu: \"%s\"\n", i, cases[i].text), fails++;
    char out[64];
    const int n = hos_playtime_format(98765, out, sizeof out);
    uint64_t back = 0;
    if (strcmp(out, "total_seconds 98765\n") || !hos_playtime_parse(out, (size_t)n, &back) || back != 98765)
        printf("FAIL: the written text \"%s\" does not read back\n", out), fails++;
    if (!fails) puts("PASS");
    return fails != 0;
}
"""


def cut(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


class Playtime(unittest.TestCase):
    def setUp(self):
        self.src = (ROOT / "host" / "playtime.c").read_text(encoding="utf-8")

    def test_what_reads_as_a_total(self):
        cc = shutil.which("gcc") or shutil.which("clang")
        if not cc:
            self.skipTest("no C compiler")
        code = cut(self.src, "int hos_playtime_parse(", "#ifdef _WIN32")
        with tempfile.TemporaryDirectory(prefix="longshot-playtime-") as tmp:
            tmp = Path(tmp)
            (tmp / "t.c").write_text(FIXTURE.replace("/* CUT */", code), encoding="utf-8")
            binary = tmp / ("t.exe" if sys.platform == "win32" else "t")
            build = subprocess.run([cc, "-std=gnu11", "-Wall", "-Werror", str(tmp / "t.c"), "-o", str(binary)],
                                   text=True, capture_output=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(binary)], text=True, capture_output=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_the_total_is_written_by_replacing_the_file(self):
        save = cut(self.src, "static void save(uint64_t ms) {", "static int game_in_front(void) {")
        self.assertIn('fopen(tmp, "wb")', save, "written to the temporary file first")
        self.assertIn("MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING", save, "then over the old one")
        self.assertLess(save.index("fclose(f)"), save.index("MoveFileExA"), "closed before it replaces")

    def test_an_unread_total_is_never_written_over(self):
        load = cut(self.src, "static int load(void) {", "/* The total written whole")
        self.assertIn("MoveFileExA(path, bad", load, "a damaged file is kept aside")
        self.assertIn("return 0;", load, "and when that fails, no counting (so no write) this run")
        start = cut(self.src, "void hos_playtime_start(void) {", "#else")
        self.assertLess(start.index("if (!load()) return;"), start.index("CreateThread"))


if __name__ == "__main__":
    raise SystemExit(unittest.main(verbosity=1))
