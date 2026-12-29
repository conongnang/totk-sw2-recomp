"""The log says why TotK starts a Blood Moon (host/totk_shortage.c), with no game.

TotK's panic Blood Moon says only "MSF" and letters, a diag call each. GitHub issue 31 could not be judged from that: the
log named no figure, and a scheduled Blood Moon left nothing at all. The file is compiled whole against a fake guest
memory:

- "MSF", "R", "Ph", "" give one line with both letters, the resource memory's room, target, limit and idle resources read
  through the game's pointers, and one with the settings; the game's other lines give nothing;
- a Blood Moon's movie after it says so and how long after, and the next one without a shortage says that;
- another movie, or another game, says nothing; a manager not made yet is no fault.

python -I -B tests/test_totk_shortage_log.py [--cc clang]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int totk = 1;
static int hos_game_is_totk(void) { return totk; }
static char out[8192];
static int lines;
static void hos_log(const char *f, ...) {
    va_list a;
    va_start(a, f);
    const size_t n = strlen(out);
    vsnprintf(out + n, sizeof out - n, f, a);
    va_end(a);
    strcat(out, "\n"), lines++;
}
static int64_t clock_ns = 1000000000;
static int64_t hos_now_ns(void) { return clock_ns; }
#define HOS_SETTING_START(field, otherwise) (otherwise)
int hos_totk_distance_choice(void) { return 3; }
int hos_totk_distance_pct(int c) { return c == 3 ? 150 : 100; }
uint64_t hos_mapped_pages(void) { return 1068ull << 20; }
uint64_t hos_room_left(void) { return 9ull << 20; }

/* the fake guest: the words the file follows, by address; any other address is not mapped */
static struct { uint64_t at, v; } words[32];
static int nwords, poor;
static void put(uint64_t at, uint64_t v) { words[nwords].at = at, words[nwords++].v = v; }
static void *hos_guest_range(uint64_t a, uint64_t n) {
    (void)n;
    for (int i = 0; i < nwords; i++) if (words[i].at == a) return &words[i].v;
    return NULL;
}
#include "ENV_H"
SOURCE

#define CHECK(c) do { if (!(c)) { printf("FAIL: %s\n%s", #c, out); return 1; } } while (0)
static void piece(const char *s) { hos_totk_shortage_piece(s); }
static void clear(void) { out[0] = 0, lines = 0; }
int main(void) {
    (void)poor;
    piece("MSF"), piece("R"), piece("");   /* (no manager made yet) */
    CHECK(strstr(out, "(reason R)") && strstr(out, "-1 idle"));
    clear();
    put(0x83acfb70, 0x1000), put(0x1000, 0x2000), put(0x2020, 0x3000), put(0x3038, 0x4000);
    put(0x4020, 40 << 20), put(0x4028, 10 << 20), put(0x4060, 7);
    hos_totk_movie_opened("rom:/Movie/DmT_SY_BloodyMoon_PreRender.webm");
    clear();
    piece("a line of the game's"), piece("R"), piece("");
    CHECK(lines == 0);
    piece("MSF"), piece("R"), piece("Ph");
    CHECK(lines == 0);
    piece("");
    CHECK(lines == 2 && strstr(out, "(reason R Ph)") && strstr(out, "9.0 MB free (target 40.0, limit 10.0), 7 idle"));
    CHECK(strstr(out, "Draw distance 150 %"));
    clear(), clock_ns += 4000000000ll;
    hos_totk_movie_opened("rom:/Movie/Dm_ZE_0004_PreRender.webm");
    CHECK(lines == 0);
    hos_totk_movie_opened("rom:/Movie/DmT_SY_BloodyMoon_PreRender.webm");
    CHECK(lines == 1 && strstr(out, "4 s after the game ran short"));
    clear();
    hos_totk_movie_opened("rom:/Movie/DmT_SY_BloodyMoon_PreRender.webm");
    CHECK(lines == 1 && strstr(out, "had not run short"));
    clear(), totk = 0;
    piece("MSF"), piece("R"), piece(""), hos_totk_movie_opened("DmT_SY_BloodyMoon_PreRender.webm");
    CHECK(lines == 0);
    return 0;
}
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", default="clang")
    args = ap.parse_args()
    source = (ROOT / "host/totk_shortage.c").read_text(encoding="utf-8")
    source = "\n".join(line for line in source.splitlines() if not line.startswith('#include "'))
    fixture = FIXTURE.replace("ENV_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix()).replace("SOURCE", source)
    with tempfile.TemporaryDirectory(prefix="totk-shortage-") as tmp:
        c, exe = Path(tmp) / "fixture.c", Path(tmp) / "fixture.exe"
        c.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(c), "-o",
                        str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    # The two callers hand it the game's log and its movies
    assert "hos_totk_shortage_piece(buf);" in (ROOT / "host/nn_diag.c").read_text(encoding="utf-8")
    assert "hos_totk_movie_opened(g);" in (ROOT / "host/nn_fs.c").read_text(encoding="utf-8")
    print("PASS: the log says why TotK starts a Blood Moon")


if __name__ == "__main__":
    main()
