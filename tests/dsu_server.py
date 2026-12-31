"""A small DSU (Cemuhook UDP) server for checks: one controller lying in the hands that turns, tilts or lies still, as
a real server sends it (tests/test_dsu.py, and a game run by hand).

  python -I tests/dsu_server.py [--port 26760] [--slot 0] [--rate 200] [--move turn|tilt|still|none] [--speed 30]
      [--seconds 60]

`turn` turns it about the vertical: 2 s to the right at --speed degrees a second, 2 s still, 2 s back, 2 s still, again
and again; `tilt` does the same with its front (up first); `still` holds it; `none` is a controller without sensors.
The readings carry a real sensor's noise, and a turn a hand's unevenness (15% at 3 Hz): a turn at one exact rate is
what a drifting gyroscope on a table reads, and host/hos_motion.h learns it as one. It answers on 127.0.0.1 alone."""
import argparse
import math
import random
import socket
import struct
import time
import zlib

VERSION, INFO, DATA = 1001, 0x100001, 0x100002


def message(magic, sender, kind, payload):
    head = magic + struct.pack("<HH", VERSION, len(payload) + 4)
    rest = struct.pack("<II", sender, kind) + payload
    return head + struct.pack("<I", zlib.crc32(head + bytes(4) + rest)) + rest


def request(d):
    """A client's message as (type, payload), None when it is not one."""
    if len(d) < 20 or d[:4] != b"DSUC" or struct.unpack_from("<HH", d, 4) != (VERSION, len(d) - 16):
        return None
    if zlib.crc32(d[:8] + bytes(4) + d[12:]) != struct.unpack_from("<I", d, 8)[0]:
        return None
    return struct.unpack_from("<I", d, 16)[0], d[20:]


def head(slot, there):
    return struct.pack("<BBBB6sB", slot, 2, 2, 1, b"\0\0\0\0\0\1", 5) if there else struct.pack("<B10x", slot)


def data(slot, number, stamp, accel, gyro):
    return message(b"DSUS", 1, DATA, head(slot, True) + struct.pack("<BI", 1, number) + bytes(4) + b"\x80" * 4 + bytes(24)
                   + struct.pack("<Q6f", stamp, *accel, *gyro))


class Motion:
    """The controller's readings, in the protocol's units and axes."""

    def __init__(self, move, speed):
        self.move, self.speed, self.pitch = move, speed, 0.0
        self.random = random.Random(38)

    def read(self, t, dt):
        """At t seconds, dt after the last: (accelerometer in g, gyroscope in degrees a second)."""
        if self.move == "none":
            return (0.0,) * 3, (0.0,) * 3
        rate = {0: self.speed, 2: -self.speed}.get(int(t / 2) % 4, 0.0) if self.move != "still" else 0.0
        rate *= 1 + .15 * math.sin(6 * math.pi * t)
        pitch, yaw = (rate, 0.0) if self.move == "tilt" else (0.0, rate)
        self.pitch += pitch * dt
        p = math.radians(self.pitch)
        near = self.random.gauss
        accel = near(0, .002), -math.cos(p) + near(0, .002), math.sin(p) + near(0, .002)
        return accel, tuple(v + near(0, .05) for v in (pitch, yaw, 0.0))


def serve(sock, slot, rate, move, speed, seconds):
    """Answers for `seconds`; a client that has not asked for 5 s is sent nothing more."""
    sock.setblocking(False)
    motion, clients, began, last, number = Motion(move, speed), {}, time.perf_counter(), 0.0, 0
    while (now := time.perf_counter() - began) < seconds:
        while True:
            try:
                d, who = sock.recvfrom(256)
            except (BlockingIOError, ConnectionResetError):
                break
            asked = request(d)
            if asked is None:
                continue
            kind, p = asked
            if kind == INFO:
                for s in p[4:4 + min(4, struct.unpack_from("<i", p)[0])]:
                    sock.sendto(message(b"DSUS", 1, INFO, head(s, s == slot) + b"\0"), who)
            elif kind == DATA and (p[0] == 0 or p[1] == slot):
                if who not in clients:
                    print(f"dsu_server: {now:.1f} s: motion asked for", flush=True)
                clients[who] = now
        accel, gyro = motion.read(now, now - last)
        last, number = now, number + 1
        for who in [w for w, t in clients.items() if now - t < 5]:
            sock.sendto(data(slot, number, int(now * 1e6) + 1, accel, gyro), who)
        time.sleep(max(0.0, 1 / rate - (time.perf_counter() - began - now)))


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--port", type=int, default=26760)
    a.add_argument("--slot", type=int, default=0)
    a.add_argument("--rate", type=float, default=200)
    a.add_argument("--move", choices=["turn", "tilt", "still", "none"], default="turn")
    a.add_argument("--speed", type=float, default=30)
    a.add_argument("--seconds", type=float, default=60)
    a = a.parse_args()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", a.port))
        print(f"dsu_server: 127.0.0.1:{s.getsockname()[1]}", flush=True)
        serve(s, a.slot, a.rate, a.move, a.speed, a.seconds)


if __name__ == "__main__":
    main()
