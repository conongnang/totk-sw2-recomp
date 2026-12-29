"""A draw's uniform buffers do not walk every pending uniform update (issue 29).

TotK updates small uniform blocks 500 to 800 times a frame in heavy places, and the updates of every submission still in
flight stay in one list. Each update empties the caches in front of that list, so nearly every buffer under an update, and
every range near one, walked the whole list again: about 12 ms of a frame's 20 on a Ryzen 7 9800X3D with an RTX 5090.

The real functions of gpu/vk/vk_replay.cpp are compiled here over a list that counts the updates looked at:
- a heavy frame's lookups look at a few updates each, not at the list;
- through random updates, prunes, dropped updates and lookups, each answer and each byte is what applying every update in
  order gives, with the index (RX_VK_UB_INDEX unset), without it (0), and with both compared (2, which finds no difference).

python -I -B tests/test_ub_index.py [--cxx g++]
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between, block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]
INDEX = ROOT / "gpu" / "vk" / "ub_index.h"

FRONT = r'''
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <random>
#include <vector>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
static uint64_t visited = 0;   // (updates looked at)
/// The update list, counting each element read
template <class T> struct Counted {
    std::deque<T> d;
    struct const_iterator {
        typename std::deque<T>::const_iterator it;
        const T& operator*() const { visited++; return *it; }
        const T* operator->() const { visited++; return &*it; }
        const_iterator& operator++() { ++it; return *this; }
        const_iterator operator+(ptrdiff_t n) const { return {it + n}; }
        bool operator!=(const const_iterator& o) const { return it != o.it; }
        bool operator==(const const_iterator& o) const { return it == o.it; }
    };
    const_iterator cbegin() const { return {d.cbegin()}; }
    const_iterator begin() const { return {d.cbegin()}; }
    const_iterator end() const { return {d.cend()}; }
    const T& operator[](size_t i) const { visited++; return d[i]; }
    const T& front() const { return d.front(); }
    const T& back() const { return d.back(); }
    size_t size() const { return d.size(); }
    bool empty() const { return d.empty(); }
    void push_back(T&& v) { d.push_back(std::move(v)); }
    void pop_front() { d.pop_front(); }
    void resize(size_t n) { d.resize(n); }
};
static const uint64_t G = 0x10000000ull, GN = 1ull << 20;
static std::vector<uint8_t> guest(GN), stream(16 << 20);
static uint64_t used = 0;
static int index_mode = -1;   // (RX_VK_UB_INDEX, -1 unset)
bool env_on(const char*) { return false; }
bool env_on_or(const char*, int d) { return d != 0; }
int env_int(const char* name, int d) { return !std::strcmp(name, "RX_VK_UB_INDEX") && index_mode >= 0 ? index_mode : d; }
static int logged = 0;
void logf(const char*, ...) { logged++; }
struct Host { int (*ab_value)(const char*, int) = nullptr; };
[[maybe_unused]] static Host* host = nullptr;
uint64_t memory_capture_view() { return 1; }
uint32_t memory_page_stamp(uint64_t) { return 0; }
bool memory_read_as_submitted(uint64_t a, void* d, uint64_t n) {
    if (a < G || a + n > G + GN) return false;
    std::memcpy(d, guest.data() + (a - G), n);
    return true;
}
bool stream_holds(const uint8_t* b, uint64_t at, uint64_t n) { return b == stream.data() && at + n <= used; }
uint64_t stream_alloc(uint64_t n, uint64_t al) {
    used = (used + al - 1) & ~(al - 1);
    if (used + n > stream.size()) return UINT64_MAX;
    const uint64_t a = used;
    used += n;
    return a;
}
struct AheadReads { int n = 0; bool over = false; struct { uint64_t at; uint32_t n; } r[16]; };
[[maybe_unused]] static thread_local AheadReads* ahead_reads = nullptr;
int64_t st_ub_overlays = 0;
'''

BACK = r'''
static void update(uint64_t value, uint64_t dst, std::vector<uint8_t> bytes) {
    const uint64_t n = bytes.size();
    UbUpdate up{value, dst, std::move(bytes)};
    @PUSH@
    (void)n;
}
static void drop_to(size_t n) {   // (bench_frame's: the newest updates dropped)
    ub_updates.resize(n);
    @DROPPED@
    ub_list_epoch.fetch_add(1);
}
static void recording(uint64_t value) {
    rec_value_now = value;
    used = 0;
    @BEGIN@
}
/// What the range holds once every update is applied in order; false when none reaches it
static bool reference(uint64_t addr, uint64_t n, std::vector<uint8_t>& out) {
    out.assign(guest.data() + (addr - G), guest.data() + (addr - G) + n);
    bool any = false;
    for (const UbUpdate& u : ub_updates.d) {
        const uint64_t lo = std::max(addr, u.dst), hi = std::min(addr + n, u.dst + u.bytes.size());
        if (lo < hi) any = true, std::memcpy(out.data() + (lo - addr), u.bytes.data() + (lo - u.dst), hi - lo);
    }
    return any;
}
static void look(uint64_t addr, uint64_t n) {
    std::vector<uint8_t> want, got(n);
    const bool any = reference(addr, n, want);
    const uint64_t at = ub_overlay(addr, n, stream.data(), stream_alloc, 256);
    CHECK((at != UINT64_MAX) == any);
    if (any) CHECK(!std::memcmp(stream.data() + at, want.data(), n));
    CHECK(ahead_updated(addr, n) == any);
    CHECK(ub_read(addr, got.data(), n));
    CHECK(got == want);
}
int main(int argc, char** argv) {
    index_mode = argc > 1 ? std::atoi(argv[1]) : -1;
    std::mt19937_64 r(29);
    for (auto& b : guest) b = (uint8_t)r();
    auto bytes = [&](uint64_t n) { std::vector<uint8_t> b(n); for (auto& x : b) x = (uint8_t)r(); return b; };

    // Random work, against the reference: small and large updates, at one place again and again, across blocks and pages
    recording(1);
    uint64_t value = 1;
    for (int i = 0; i < 6000; i++) {
        const uint64_t what = r() % 100, near = G + (r() % 24) * 4096;   // (few places, so updates meet)
        if (what < 45) {
            const uint64_t n = what < 5 ? 1 + r() % 20000 : what < 25 ? 256 : 4 * (1 + r() % 200);
            update(value, near + (what < 25 ? 256 * (r() % 4) : 4 * (r() % 1024)), bytes(n));
        } else if (what < 47) {
            ub_first_of_recording = ub_updates.size();
            recording(++value);
        } else if (what < 49) {
            if (value > 3) ub_prune(value - 1 - r() % 3), recording(++value);
        } else if (what < 50 && ub_updates.size() > 4) {
            drop_to(ub_updates.size() - r() % 4);
        } else {
            look(near + 4 * (r() % 1024), what < 70 ? 4 : what < 95 ? 16 * (1 + r() % 64) : 1 + r() % 60000);
        }
    }
    ub_prune(value);
    CHECK(ub_updates.empty());
    look(G + 512, 512);
    CHECK(logged == 0 || index_mode != 2);

    // A heavy frame as issue 29's: 810 updates a frame, three frames in flight, 9,650 draws, a buffer under an update for
    // 1,180 of them and three that are not for each
    uint64_t looks = 0;
    for (int f = 0; f < 5; f++) {
        ub_first_of_recording = ub_updates.size();
        recording(value + 1 + f);
        if (f >= 3) ub_prune(value + 1 + f - 3);
        uint64_t last = G;
        if (f == 4) visited = 0;
        for (int d = 0; d < 9650; d++) {
            if (d * 810 / 9650 != (d + 1) * 810 / 9650) last = G + 4096 * (r() % 200) + 256 * (r() % 16), update(value + 1 + f, last, bytes(256));
            const uint64_t at[4] = {d % 8 ? G + 0xe0000 : last, G + 0xd0000 + 1024 * (d / 40 % 64), G + 0xe0000 + 512 * (d % 32), G + 0xf0000 + 256 * (d % 64)};
            for (uint64_t a : at) {
                ub_overlay(a, 512, stream.data(), stream_alloc, 256);
                looks++;
            }
        }
    }
    looks /= 5;
    std::printf("RX_VK_UB_INDEX %d: a heavy frame's %llu lookups looked at %llu updates (%.2f each) of %zu pending\n", index_mode,
                (unsigned long long)looks, (unsigned long long)visited, (double)visited / (double)looks, ub_updates.size());
    if (index_mode < 0) CHECK(visited < looks);
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    source = (ROOT / "gpu" / "vk" / "vk_replay.cpp").read_text(encoding="utf-8")
    envelope = (ROOT / "gpu" / "vk" / "ubo_ssbo_fast.h").read_text(encoding="utf-8")
    ubs = between(source, "struct UbUpdate {", "} // namespace\n", unique=False).replace("std::deque<UbUpdate>", "Counted<UbUpdate>")
    looks = between(source, "/// The open gap around", "bool draw_pass_open();").replace("std::deque<UbUpdate>", "Counted<UbUpdate>")
    # (what the replay does with a new update and with a frame's dropped ones, taken from it: the index kept in step)
    push = between(source, "ub_updates.push_back(std::move(up));", "ub_gen++;").replace("u.dst", "dst").replace("u.size", "n")
    dropped = between(source, "ub_updates.resize(ub_before);", "const auto t0").split("\n", 1)[1]
    begin = "ub_index_begin_recording();" if "void ub_index_begin_recording()" in source else ""
    fixture = "\n".join([
        FRONT, block(envelope, "struct UbActiveEnvelope {") + ";\ninline UbActiveEnvelope g_ub_active{};",
        f'#include "{INDEX.as_posix()}"\nusing namespace mkwvk;' if INDEX.exists() else "", ubs, looks,
        BACK.replace("@PUSH@", push).replace("@DROPPED@", dropped).replace("@BEGIN@", begin)])
    with tempfile.TemporaryDirectory(prefix="ub-index-") as tmp:
        cpp = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / "fixture.exe"
        cpp.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        "-D_CRT_SECURE_NO_WARNINGS", str(cpp), "-o", str(exe)], check=True)
        for mode in ([], ["0"], ["2"]):
            if subprocess.run([str(exe), *mode]).returncode:
                raise SystemExit(f"FAIL: RX_VK_UB_INDEX={mode[0] if mode else '(unset)'}")
    print("PASS: a uniform buffer looks at the updates near it, and holds what applying them all in order gives")


if __name__ == "__main__":
    main()
