"""Render enable off holds back draws and clears, never a compute dispatch (gpu/vk/vk_replay.cpp). Longshot's
gpu/vk/tests/replay/render_enable_compute.cpp (#4733): the replay's NOP_DISPATCH and NOP_DISPATCH_INDIRECT cases, cut from
the source and run with rendering on, off, and off with RX_VK_DISPATCH_RENDER_OFF=0 (left out, as before).

No GPU or game. python -I -B tests/test_dispatch_render_off.py [--cxx clang++] [--source <tree>]
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))   # (python -I leaves the check's own folder off the path)
from srccut import block  # noqa: E402

CODE = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
@@PAYLOADS@@
enum { NOP_DISPATCH = 1, NOP_DISPATCH_INDIRECT };
int64_t st_dispatches_render_off;
bool env_on_or(const char* name, int unset) { const char* v = getenv(name); return v ? strcmp(v, "0") != 0 : unset != 0; }
@@WANTED@@
struct NvnState { bool render_enabled = true; };
struct Call { uint32_t x, y, z; uint64_t indirect; };
std::vector<Call> calls;
int tails;
void skip_tail_before_dispatch(int&, const NvnState&) { tails++; }
void dispatch(int&, NvnState&, uint32_t x, uint32_t y, uint32_t z, uint64_t at, const void*) { calls.push_back({x, y, z, at}); }
template <class T> T payload(const uint8_t* a, uint32_t n) { T v{}; memcpy(&v, a, n < sizeof v ? n : sizeof v); return v; }
template <class P> void replay(NvnState& s, int op, const P& p) {
    int cmd = 7;
    const uint8_t* a = (const uint8_t*)&p;
    const uint32_t avail = sizeof p;
    const void* turf_actor = nullptr;
    switch (op) {
    @@CASES@@
    }
}
int failed;
#define CHECK(x) ((x) ? (void)0 : (void)(failed++, printf("line %d: %s\n", __LINE__, #x)))
int main(int argc, char**) {
    const bool left_out = argc > 1;   // (RX_VK_DISPATCH_RENDER_OFF=0)
    nvn_p_dispatch d{};
    d.x = 2, d.y = 3, d.z = 4;
    nvn_p_dispatch_indirect at{};
    at.addr = 0x12340;
    NvnState s;
    replay(s, NOP_DISPATCH, d), replay(s, NOP_DISPATCH_INDIRECT, at);
    CHECK(calls.size() == 2 && tails == 2 && !st_dispatches_render_off);
    calls.clear(), tails = 0;
    s.render_enabled = false;
    replay(s, NOP_DISPATCH, d), replay(s, NOP_DISPATCH_INDIRECT, at);
    CHECK(st_dispatches_render_off == 2);
    CHECK(calls.size() == (left_out ? 0u : 2u) && tails == (left_out ? 0 : 2));
    if (!left_out && calls.size() == 2) {
        CHECK(calls[0].x == 2 && calls[0].y == 3 && calls[0].z == 4 && !calls[0].indirect);
        CHECK(calls[1].indirect == 0x12340);
    }
    return failed ? 1 : 0;
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="clang++")
    p.add_argument("--source", type=Path, default=ROOT)
    a = p.parse_args()
    replay = (a.source / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    nvn = (a.source / "gpu/render/rx_nvn.h").read_text(encoding="utf-8")
    payloads = re.findall(r"typedef struct \{[^}]*\} nvn_p_dispatch(?:_indirect)?;", nvn)
    code = (CODE.replace("@@PAYLOADS@@", "\n".join(payloads))
            .replace("@@WANTED@@", block(replay, "bool dispatch_wanted("))
            .replace("@@CASES@@", block(replay, "case NOP_DISPATCH: {") + "\n" + block(replay, "case NOP_DISPATCH_INDIRECT: {")))
    env = {k: v for k, v in os.environ.items() if k != "RX_VK_DISPATCH_RENDER_OFF"}
    with tempfile.TemporaryDirectory(prefix="dispatch-render-off-") as tmp:
        cpp, exe = Path(tmp) / "t.cpp", Path(tmp) / ("t.exe" if os.name == "nt" else "t")
        cpp.write_text(code, encoding="utf-8")
        r = subprocess.run([a.cxx, "-std=c++20", "-O1", str(cpp), "-o", str(exe)] + (["-static"] if os.name == "nt" else []),
                           capture_output=True, text=True, timeout=120)
        if r.returncode:
            sys.exit(r.stdout + r.stderr + "FAIL: the replay's dispatch cases did not build against the stand-ins")
        for args, extra in (([], {}), (["left-out"], {"RX_VK_DISPATCH_RENDER_OFF": "0"})):
            r = subprocess.run([str(exe), *args], capture_output=True, text=True, timeout=30, env={**env, **extra})
            if r.returncode:
                sys.exit(r.stdout + r.stderr + "FAIL: dispatches with render enable off" + (", RX_VK_DISPATCH_RENDER_OFF=0" if args else ""))
    print("PASS: a dispatch runs whether or not rendering is on (RX_VK_DISPATCH_RENDER_OFF=0: left out while it is off)")


if __name__ == "__main__":
    main()
