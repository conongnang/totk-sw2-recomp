"""GetCommandMemoryUsed and GetControlMemoryUsed after CallCommands and CopyCommands count as the console driver counts.

The bug (TotK Recomp 054390e and 7795c0a, after MacNativeGames 6909dbb7): the port inlines a called or copied recording
into the caller, and added the inlined records' bytes to the command memory it reports for both. On the console a call
takes control memory only (one 24-byte entry a called handle) and a copy adds the copied recording's hardware size. The
game measures small recordings and sizes renderer memory pools from them; MacNativeGames traced a renderer heap crash
near Zora's Domain to the larger sizes. A buffer that only called recordings must still report control memory, or the
game reads it as empty.

The fixture compiles the accounting helpers and the Get*MemoryUsed and AddCommandMemory bodies from host/nvn_native.c
and plays recordings through them: a callee with two binds, a caller with one bind and a call, a copy, a call-only
buffer, and command memory added in the middle of a recording.

python -I -B tests/test_nvn_call_memory.py [--cc clang] [--source host/nvn_native.c]
"""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "clang"]

ROOT = Path(__file__).resolve().parents[1]


def block(text, marker):
    """The source text of the function block starting at marker, braces balanced."""
    start = text.index(marker)
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


FIXTURE = r'''#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
typedef struct {
    uint32_t recording;
    uint64_t ctl_size, game_size, cmd_used, ctl_used, hw_used, last_rec, hw_start;
} nvn_cmd;
typedef struct { uint64_t magic, bytes, cls, hw; } copy_prefix;
#define GP(a) ((void *)(uintptr_t)(a))
#define P(i) ((void *)(c->x[i] ? GP(c->x[i]) : NULL))
#define CB(p) ((nvn_cmd *)(p))
#define U64(i) (c->x[i])
#define RET(v) (c->x[0] = (uint64_t)(v))
#define NV(name) __attribute__((noinline)) static void n_##name(Ctx *c, void *u_)
static void hos_log(const char *fmt, ...) { (void)fmt; }
HELPERS
static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)
static uint64_t used(nvn_cmd *o) { Ctx c = {{(uint64_t)(uintptr_t)o}}; n_nvnCommandBufferGetCommandMemoryUsed(&c, NULL); return c.x[0]; }
static uint64_t ctl(nvn_cmd *o) { Ctx c = {{(uint64_t)(uintptr_t)o}}; n_nvnCommandBufferGetControlMemoryUsed(&c, NULL); return c.x[0]; }
static void add_memory(nvn_cmd *o, uint64_t size) {
    Ctx c = {{(uint64_t)(uintptr_t)o, 0, 0, size}};
    n_nvnCommandBufferAddCommandMemory(&c, NULL);
}
/* BeginRecording's and a record's accounting as host/nvn_native.c does it (cmd_alloc, BEGIN's 8 bytes taken back) */
static void begin(nvn_cmd *o) { o->recording = 1; o->hw_start = o->hw_used; }
static void record(nvn_cmd *o, uint64_t hw) { o->cmd_used += hw; o->hw_used += hw; o->last_rec = hw; }
static void end(nvn_cmd *o, copy_prefix *pre) { o->recording = 0; rec_account_end(o, pre); o->ctl_used += CTL_PER_RECORDING; }

int main(void) {
    nvn_cmd a = {0}, b = {0}, d = {0}, e = {0}, f = {0};
    for (nvn_cmd *o = &a; o; o = o == &a ? &b : o == &b ? &d : o == &d ? &e : o == &e ? &f : NULL) {
        o->ctl_size = 0x1000;
        add_memory(o, 0x1000);
    }
    /* the callee: two uniform buffer binds, 16 bytes each on the hardware; our records for them are 48 bytes */
    copy_prefix callee = {0};
    begin(&a);
    record(&a, 16);
    record(&a, 16);
    end(&a, &callee);
    CHECK(callee.hw == 32, "the callee's hardware size is its two binds: %llu", (unsigned long long)callee.hw);
    /* the caller: one bind and a call of the callee */
    begin(&b);
    record(&b, 8);
    rec_account_inline(&b, callee.hw, 48, 1);
    CHECK(used(&b) == 8, "a call adds no command memory: %llu (the old accounting: 56)", (unsigned long long)used(&b));
    CHECK(ctl(&b) == CTL_PER_CALL, "a call adds one control entry: %llu", (unsigned long long)ctl(&b));
    /* a copy adds the callee's hardware size, not the 48 bytes of our records */
    begin(&d);
    rec_account_inline(&d, callee.hw, 48, 0);
    CHECK(used(&d) == 32, "a copy adds the copied recording's hardware size: %llu", (unsigned long long)used(&d));
    CHECK(ctl(&d) == 0, "a copy adds no control memory: %llu", (unsigned long long)ctl(&d));
    /* a buffer that only called a recording is not empty */
    begin(&e);
    rec_account_inline(&e, callee.hw, 48, 1);
    CHECK(used(&e) == 0 && ctl(&e) > 0, "a call-only buffer: command %llu, control %llu", (unsigned long long)used(&e),
          (unsigned long long)ctl(&e));
    /* command memory added in the middle of a recording: the recording's size stays whole */
    copy_prefix split = {0};
    record(&f, 40);
    begin(&f);
    record(&f, 16);
    add_memory(&f, 0x1000);
    record(&f, 10);
    end(&f, &split);
    CHECK(split.hw == 26, "a recording across AddCommandMemory keeps its whole size: %llu", (unsigned long long)split.hw);
    CHECK(used(&f) == 10, "the new memory's use: %llu", (unsigned long long)used(&f));
    if (fails) return 1;
    puts("PASS: calls take control memory only, copies their recording's hardware size");
    return 0;
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="clang", help="C compiler (clang or gcc)")
    p.add_argument("--source", default=str(ROOT / "host" / "nvn_native.c"), type=Path)
    a = p.parse_args()
    source = a.source.resolve().read_text(encoding="utf-8")
    try:
        enum = re.search(r"enum \{ CTL_PER_RECORDING = \d+, CTL_PER_CALL = \d+ \};", source).group(0)
        helpers = [enum, "static uint64_t calls_inlined, call_bytes_dropped;",
                   block(source, "static void rec_account_end("), block(source, "static void rec_account_inline(")]
    except (AttributeError, ValueError):
        raise SystemExit("FAIL: host/nvn_native.c has no call accounting (rec_account_end, rec_account_inline, "
                         "CTL_PER_CALL): calls and copies add the inlined records' bytes to the command memory used")
    for name in ("NV(nvnCommandBufferGetCommandMemoryUsed)", "NV(nvnCommandBufferGetControlMemoryUsed)",
                 "NV(nvnCommandBufferAddCommandMemory)"):
        helpers.append(block(source, name))
    fixture = FIXTURE.replace("HELPERS", "\n".join(helpers))
    cc = shutil.which(a.cc)
    if not cc:
        raise SystemExit("test_nvn_call_memory: no C compiler %r (pass --cc)" % a.cc)
    with tempfile.TemporaryDirectory(prefix="nvn-call-memory-") as temp:
        d = Path(temp)
        src = d / "fixture.c"
        exe = d / "fixture.exe"
        src.write_text(fixture, encoding="utf-8")
        subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", str(src),
                        "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True)
        print(result.stdout, end="")
        print(result.stderr, end="")
        if result.returncode:
            raise SystemExit("test_nvn_call_memory: the accounting differs from the console driver's")


if __name__ == "__main__":
    main()
