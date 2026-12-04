"""TotK's audio thread drains every queued sound command list (the site totk.audioDrain, host/totk_frame.c), with no game.

Above about 200 game frames a second TotK queues sound command lists faster than its audio thread takes them (one each
5 ms audio frame), and the game's guard switches its sound off for good once the ring stays full. The site sends the
thread back to its check of the ring after each list (TotK Recomp's set audiodrain). This checks the site's row (a jump
back to the check, in TotK's build only), that the engine, the Rust bindings, the C header and the owners' list all name
its callback, and the callback itself compiled against a fake context: on by default for TotK it loads x8 = [x19] (the
engine, which the check wants) and answers 1; with HOS_TOTK_AUDIO_DRAIN=0, in another game or with no engine it answers 0
and leaves x8 alone.

Run with python -I -B tests/test_totk_audio_drain.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
static int totk = 1;
static const char *drain_env;
static char *fake_getenv(const char *name) { return !strcmp(name, "HOS_TOTK_AUDIO_DRAIN") ? (char *)drain_env : NULL; }
#define getenv fake_getenv
#include "ENV_ON_H"
#undef getenv
static int hos_game_is_totk(void) { return totk; }
static void hos_log(const char *fmt, ...) { (void)fmt; }
CALLBACK
int main(int argc, char **argv) {
    (void)argc;
    const char *mode = argv[1];
    if (!strcmp(mode, "off")) drain_env = "0";
    if (!strcmp(mode, "oot")) totk = 0;
    static uint64_t thread_object[4];
    thread_object[0] = 0x1234567890ull;   /* (the engine, the thread object's first field) */
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[8] = 7;
    c.x[19] = (uint64_t)(uintptr_t)thread_object;
    const int on = !strcmp(mode, "on");
    if (!strcmp(mode, "noengine")) thread_object[0] = 0;
    const int answer = hos_site_totk_audio_drain(&c);
    if (on) {
        assert(answer == 1 && c.x[8] == 0x1234567890ull);
        c.x[19] = 0;   /* (no thread object: the game's way) */
        c.x[8] = 7;
        assert(hos_site_totk_audio_drain(&c) == 0 && c.x[8] == 7);
    } else {
        assert(answer == 0 && c.x[8] == 7);
    }
    return 0;
}
'''


def check_row():
    table = tomllib.loads((ROOT / "game/sites/sites.toml").read_text(encoding="utf-8"))
    rows = [s for s in table["site"] if s["name"] == "totk.audioDrain"]
    assert len(rows) == 1, "one totk.audioDrain row"
    row = rows[0]
    assert row["at"] == "jump" and row["engine"] == "hos_site_totk_audio_drain", row
    builds = row["builds"]
    assert list(builds) == ["6fc84352"], "TotK's build alone"
    place = builds["6fc84352"]
    assert place["fn"] == "f_8035d800" and place["to"] < place["offset"], "a jump back to the ring's check"
    # The signature ends at the instruction after the site's b (masked: its target), which tells the first ring apart
    words = row["signature"].split()
    assert row["signature_offset"] + 4 * (len(words) - 2) == place["offset"], "the b is the signature's last but one word"
    assert words[-2] == "14000000/fc000000", "the site is a b"
    for path, text in (("game/crates/game-core/src/engine.rs", 'site: "totk.audioDrain"'),
                       ("game/crates/host-sys/src/sites.rs", "totk_audio_drain => hos_site_totk_audio_drain;"),
                       ("game/crates/host-sys/src/ffi.rs", "pub fn hos_site_totk_audio_drain(c: *mut Ctx) -> c_int;"),
                       ("host/game_host.h", "int hos_site_totk_audio_drain(Ctx *c);"),
                       ("builder/crates/sites/tests/site_owners.txt", "totk.audioDrain\tcore")):
        assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    check_row()
    src = (ROOT / "host/totk_frame.c").read_text(encoding="utf-8")
    callback = block(src, "int hos_site_totk_audio_drain(Ctx *c) {")
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("CALLBACK", callback))
    with tempfile.TemporaryDirectory(prefix="totk-drain-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        for case in ("on", "off", "oot", "noengine"):
            subprocess.run([str(exe), case], check=True)
    print("PASS: TotK's audio thread drains every queued sound command list")


if __name__ == "__main__":
    main()
