#!/usr/bin/env python3
"""Motion from a DSU server, without a game (#38): the packets of tests/dsu_server.py are the protocol's, host/motion_server.h
lets a controller's own motion win, and `longshot-builder dev motion`, which asks a server with the builder's own client
(build_core::dsu), reads from that server what it sends, on the game's axes, through a stop and a new start.

python -I -B tests/test_dsu.py [--cc gcc] [--builder <longshot-builder>]"""
import argparse
import math
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsu_server as dsu  # noqa: E402

RUN_ALL_ARGS = ["--cc", "gcc"]
ROOT = Path(__file__).resolve().parents[1]
FLAGS = (subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS) if os.name == "nt" else 0

FIXTURE = r"""
#include "motion_server.h"
#include <assert.h>
int main(void) {
    assert(motion_server_read(MOTION_SERVER_MOTION, 0, 0));
    assert(!motion_server_read(MOTION_SERVER_MOTION, 1, 0));   /* a pad SDL reads the sensors of */
    assert(!motion_server_read(MOTION_SERVER_MOTION, 0, 1));   /* one the builder reads beside Steam Input */
    for (int s = 0; s <= MOTION_SERVER_NOT_NEEDED; s++) assert(s == MOTION_SERVER_MOTION || !motion_server_read(s, 0, 0));
    assert(motion_server_say(MOTION_SERVER_OFF, 0) == 0);      /* off: the gyroscope's own status as before */
    assert(motion_server_say(MOTION_SERVER_MOTION, 1) == 48);
    assert(motion_server_say(MOTION_SERVER_MOTION, 0) == 80);
    assert(motion_server_say(MOTION_SERVER_BAD_ADDRESS, 0) == 64);
    return 0;
}
"""


def packets():
    d = dsu.data(1, 7, 99, (0.1, -1.0, 0.2), (1.0, 2.0, 3.0))
    assert len(d) == 100 and d[:4] == b"DSUS"
    assert struct.unpack_from("<HH", d, 4) == (1001, 84)
    assert struct.unpack_from("<I", d, 8)[0] == zlib.crc32(d[:8] + bytes(4) + d[12:])
    assert d[20:24] == bytes([1, 2, 2, 1]) and d[31] == 1 and struct.unpack_from("<I", d, 32)[0] == 7
    assert struct.unpack_from("<Q", d, 68)[0] == 99
    assert [round(v, 3) for v in struct.unpack_from("<6f", d, 76)] == [0.1, -1.0, 0.2, 1.0, 2.0, 3.0]
    ask = dsu.message(b"DSUC", 5, dsu.DATA, bytes(8))
    assert dsu.request(ask) == (dsu.DATA, bytes(8))
    assert dsu.request(ask[:-1]) is None and dsu.request(ask[:-1] + b"\1") is None and dsu.request(d) is None


def compiled(cc):
    with tempfile.TemporaryDirectory(prefix="dsu-") as t:
        c, exe = Path(t) / "t.c", Path(t) / "t.exe"
        c.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "host"), str(c), "-o", str(exe)],
                       check=True, creationflags=FLAGS)
        subprocess.run([str(exe)], check=True, creationflags=FLAGS)


def asked(builder):
    """The builder's client against the server: turning right, off, and back as another motion."""
    def server(port, move, seconds):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind(("127.0.0.1", port))

        def run():
            with s:
                dsu.serve(s, 2, 200, move, 90, seconds)
        t = threading.Thread(target=run, daemon=True)
        t.start()
        return s.getsockname()[1], t

    port, first = server(0, "turn", 3.5)
    # (--vendor ffff: no HID device is looked at)
    p = subprocess.Popen([str(builder), "dev", "motion", "--server", f"127.0.0.1:{port}", "--vendor", "ffff",
                          "--seconds", "9"], stdout=subprocess.PIPE, text=True, encoding="utf-8", creationflags=FLAGS)
    try:
        first.join()
        lines = []
        for line in p.stdout:
            if " dsu " in line:
                lines.append(line)
                if "no motion" in line or "no answer" in line:
                    break
        else:
            raise AssertionError("the client never noticed the server's stop:\n" + "".join(lines))
        server(port, "still", 30)
        lines += [line for line in p.stdout if " dsu " in line]
    finally:
        p.wait(30)
    assert p.returncode == 0
    read = [[float(v) for v in re.findall(r"-?\d+\.\d+", line.split("gyro")[1])] for line in lines if "gyro" in line]
    turn = -math.radians(90)
    assert any(abs(r[1] - turn) < .3 and abs(r[0]) < .05 and abs(r[2]) < .05 for r in read), lines
    assert "gyro" in lines[-1], f"it did not come back: {lines}"
    assert all(abs(v) < .05 for v in read[-1][:3]) and abs(read[-1][4] - 9.81) < .1, lines[-1]


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("--cc", default="cc")
    a.add_argument("--builder", type=Path)
    a = a.parse_args()
    packets()
    compiled(a.cc)
    exe = "longshot-builder.exe" if os.name == "nt" else "longshot-builder"
    found = [a.builder] if a.builder else sorted(ROOT.glob(f"target/*/release/{exe}")) + sorted(ROOT.glob(f"target/release/{exe}"))
    has = [b for b in found if b"dev motion [--server" in b.read_bytes()]
    if a.builder:
        assert has, f"{a.builder} has no `dev motion`"
    if has:
        asked(has[0])
    print("test_dsu: OK" if has else "test_dsu: OK (no longshot-builder built here: its client not asked)")


if __name__ == "__main__":
    main()
