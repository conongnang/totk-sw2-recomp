"""TotK NS2E: a WriteTexels with the render thread waits for no GPU work (RX_VK_TEXELS_NO_WAIT; no game or GPU needed).

nvnTextureWriteTexels is the game's CPU write into a texture's memory, which on the console waits for nothing. From Longshot's
gpu/vk/tests/replay/write_texels_no_wait.cpp and texture/write_texels_guest.cpp (98f6c3fdf, its #2650), as one fixture for each:

1. write_texels, texels_written_job and the render thread's case (vk_replay.cpp, cut): the texels go into memory at once,
   without finish() and without replay_mu, and the bookkeeping is a job in order with the submits, under replay_mu.
   RX_VK_TEXELS_NO_WAIT=0, and the replay on the submitting thread, keep the wait, and so does a texture the GPU drew or with a
   page written back from a mirror before.
2. The texture side (vk_texture.cpp, cut): a texture the GPU drew is known for good, while its image is copied into guest
   memory and after a copy of a part of it, and texture_read_texels leaves the bookkeeping to its caller when told to.

3. TotK NS2E: the write's bookkeeping takes only the storage it touched as written (RX_VK_TEXELS_PART): the runs texture_read_texels
   gives hold every byte written, in block linear and linear textures, and of TotK's 5120x5120 atlas a cell's are 64 KB of its 17 MB.
   And a ReadTexels of a texture the GPU never wrote waits for nothing (RX_VK_READ_TEXELS_NO_WAIT); one of a texture the GPU
   drew gives the drawn texels: they are only in its image, and go into its memory after the GPU's work and before the copy.

Each way to get it wrong (MUTANTS) fails. Why a page written back before must wait: tests/test_wb_diff_stale_shadow.py.

python -I -B tests/test_write_texels_no_wait.py [--cxx g++]
"""
import argparse
import concurrent.futures
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between, block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

HEAD = r"""
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>
static int failures;
#define CHECK(ok) do { if (!(ok)) std::printf("FAIL line %d: %s\n", __LINE__, #ok), failures++; } while (0)
#define REQUIRE(ok) do { if (!(ok)) { std::printf("FAIL line %d: %s\n", __LINE__, #ok); return 1; } } while (0)
"""

REPLAY = HEAD + r"""
using TexelRuns = std::vector<std::pair<uint64_t, uint64_t>>;
namespace catchup { enum Cause { kWriteTexels, kReadTexels }; struct Held { Held(Cause, uint64_t, uint64_t) {} ~Held() {} }; }
struct Layout { uint64_t size = 4096; };
struct DescOf { unsigned width = 0, height = 0, depth = 0; int format = 0; };
struct nvn_tex { uint64_t gpu = 0; int id = 0; Layout L{}; DescOf d{}; };
struct Host { static uint64_t gpu_guest(uint64_t gpu) { return gpu + 0x100000; } } the_host;   // (not the GPU address)
[[maybe_unused]] static Host* host = &the_host;
static uint64_t written_back_at = 0;   // (guest: a page there was written back from a mirror before)
[[maybe_unused]] static bool memory_writeback_ever(uint64_t guest, uint64_t size) {
    return written_back_at && written_back_at >= guest && written_back_at < guest + size;
}
static uint64_t drawn_at = 0;   // (GPU address: a texture the GPU drew there)
[[maybe_unused]] static bool texture_gpu_written_ever(uint64_t gpu, uint64_t size) {
    return drawn_at && drawn_at >= gpu && drawn_at < gpu + size;
}
struct NVNcopyRegion { int width = 0, height = 0, depth = 0, xoffset = 0, yoffset = 0, zoffset = 0; };
struct Texture { bool gpu_written = false, released = false; };
struct Mu {   // (replay_mu: only whether it is held)
    bool held = false;
    void lock() { held = true; }
    void unlock() { held = false; }
} replay_mu;
static bool async = true;
static int switch_value = -1;   // (-1: unset)
[[maybe_unused]] static bool async_on() { return async; }
[[maybe_unused]] static bool env_on_or(const char* name, int def) {
    CHECK(std::string(name) == "RX_VK_TEXELS_NO_WAIT" || std::string(name) == "RX_VK_READ_TEXELS_NO_WAIT");
    return switch_value < 0 ? def != 0 : switch_value != 0;
}
[[maybe_unused]] static bool env_on(const char*) { return false; }
[[maybe_unused]] static Texture* texture_get(const nvn_tex*, bool) { return nullptr; }
static int finishes;
static void finish() {
    CHECK(!replay_mu.held);
    finishes++;
}
static bool listed = false;   // (the texture at drawn_at is among those whose drawn texels are not in memory yet)
static int flushes = 0, memory_holds = 1;   // (1: what was there before the drawing, 7: the drawn texels)
[[maybe_unused]] static bool texture_gpu_written_in(uint64_t gpu, uint64_t size) { return listed && texture_gpu_written_ever(gpu, size); }
[[maybe_unused]] static int texture_flush_to_guest(uint64_t gpu, uint64_t size) {
    CHECK(finishes == 1 && replay_mu.held && gpu == 0x1000 && size == 4096);
    flushes++, memory_holds = 7, listed = false;
    return 1;
}
struct Call { bool write, bookkeeping, locked; };
static std::vector<Call> calls;
static bool texture_read_texels(const nvn_tex* t, unsigned, unsigned, const NVNcopyRegion*, uint8_t* data, uint64_t, uint64_t, bool write,
                                bool bookkeeping = true, TexelRuns* wrote = nullptr) {
    calls.push_back({write, bookkeeping, replay_mu.held});
    if (wrote) wrote->push_back({64, 128});
    if (!write) *data = (uint8_t)memory_holds;
    return t && t->gpu;   // (false: nothing copied)
}
struct Written { int id; bool locked; TexelRuns wrote; };
static std::vector<Written> written;
static void texture_texels_written(const nvn_tex* t, const TexelRuns& w) { written.push_back({t->id, replay_mu.held, w}); }
enum JobKind { JOB_SUBMIT, JOB_TEXELS_WRITTEN };
struct Job { JobKind kind; nvn_tex tex{}; bool has_tex = false; TexelRuns wrote{}; };
static std::vector<Job> jobs;
static void enqueue(Job&& j) { jobs.push_back(std::move(j)); }
static bool mirrored = true;
[[maybe_unused]] static bool pools_mirrored() { return mirrored; }
static int log_lines;
template <class... A> static void logf(const char*, A...) { log_lines++; }
@JOB@
@WRITE@
@READS@
static void run_job(Job& j) {
    switch (j.kind) {
@CASE@
        default: break;
    }
}
static int write(bool render_thread, int value, uint64_t gpu = 0x1000) {
    async = render_thread, switch_value = value;
    finishes = 0, calls.clear(), written.clear(), jobs.clear();
    const nvn_tex t{gpu, 7};
    const NVNcopyRegion r{4};
    const uint8_t texels[64] = {};
    write_texels(&t, 0, 0, &r, texels, 16, 64);
    REQUIRE(calls.size() == 1);
    CHECK(calls[0].write);
    return 0;
}
static int read(bool render_thread, int value) {
    async = render_thread, switch_value = value;
    finishes = 0, calls.clear();
    const nvn_tex t{0x1000, 7};
    const NVNcopyRegion r{4};
    uint8_t texels[64];
    read_texels(&t, 0, 0, &r, texels, 16, 64);
    CHECK(calls.size() == 1 && !calls[0].write && calls[0].locked == (finishes == 1));
    return texels[0];
}
static void waited() {   // (all GPU work first, then the write and its bookkeeping under replay_mu)
    CHECK(finishes == 1);
    CHECK(calls[0].locked);
    CHECK(calls[0].bookkeeping);
    CHECK(jobs.empty());
}
int main() {
    // with the render thread a WriteTexels waits for no GPU work
    REQUIRE(!write(true, -1));
    CHECK(finishes == 0);
    CHECK(!calls[0].locked);
    CHECK(!calls[0].bookkeeping);
    CHECK(written.empty());   // (not on the game's thread)
    REQUIRE(jobs.size() == 1);
    CHECK(jobs[0].kind == JOB_TEXELS_WRITTEN);
    CHECK(jobs[0].has_tex);
    run_job(jobs[0]);
    REQUIRE(written.size() == 1);
    CHECK(written[0].id == 7);
    CHECK(written[0].locked);
    CHECK((written[0].wrote == TexelRuns{{64, 128}}));   // (what the write touched goes with the job)
    // a page's first write-back between the write and its job is logged
    log_lines = 0;
    REQUIRE(!write(true, -1));
    run_job(jobs[0]);
    CHECK(log_lines == 0);
    REQUIRE(!write(true, -1));
    written_back_at = Host::gpu_guest(0x1000) + 100;   // (recorded after the write)
    REQUIRE(jobs.size() == 1);
    run_job(jobs[0]);
    CHECK(log_lines == 1);
    CHECK(written.size() == 1);   // (the bookkeeping all the same)
    mirrored = false;             // (a mark is a GPU write in place: no older copy)
    run_job(jobs[0]);
    CHECK(log_lines == 1);
    CHECK(written.size() == 2);
    mirrored = true;
    // a texture with a page written back before waits as before; one before that page does not
    REQUIRE(!write(true, -1));
    waited();
    written_back_at = Host::gpu_guest(0x1000) + 4096;
    REQUIRE(!write(true, -1));
    CHECK(finishes == 0);
    written_back_at = 0;
    // and so does a texture the GPU drew
    drawn_at = 0x1000 + 100;
    REQUIRE(!write(true, -1));
    waited();
    drawn_at = 0x1000 + 4096;
    REQUIRE(!write(true, -1));
    CHECK(finishes == 0);
    drawn_at = 0;
    // a write that copied nothing queues no bookkeeping
    REQUIRE(!write(true, -1, 0));
    CHECK(finishes == 0);
    CHECK(jobs.empty());
    // RX_VK_TEXELS_NO_WAIT=0, and no render thread: as before
    REQUIRE(!write(true, 0));
    waited();
    REQUIRE(!write(false, -1));
    waited();
    // a ReadTexels waits only where the GPU wrote: a drawn texture, or a page written back
    read(true, -1);
    CHECK(finishes == 0);
    drawn_at = 0x1000 + 100, read(true, -1);
    CHECK(finishes == 1 && flushes == 0);   // (its texels went into memory before)
    // and one whose texels are only in its image gets them, with the render thread and without
    listed = true;
    CHECK(read(true, -1) == 7 && flushes == 1);
    listed = true, memory_holds = 1;
    CHECK(read(false, -1) == 7 && flushes == 2);
    drawn_at = 0x1000 + 4096, listed = true, memory_holds = 1;
    CHECK(read(false, -1) == 1 && flushes == 2);   // (another texture's)
    drawn_at = 0, listed = false;
    written_back_at = Host::gpu_guest(0x1000) + 100, read(true, -1), written_back_at = 0;
    CHECK(finishes == 1);
    read(true, 0);
    CHECK(finishes == 1);
    read(false, -1);
    CHECK(finishes == 1);
    if (!failures) std::puts("PASS: a WriteTexels with the render thread waits for no GPU work");
    return failures != 0;
}
"""

TEXTURE = HEAD + r"""
using TexelRuns = std::vector<std::pair<uint64_t, uint64_t>>;
#include "flush_left.h"
#include "page_marks.h"
using mkwvk::FlushLeft;
using mkwvk::PageMarks;
struct Layout { uint64_t size = 64, layer_size = 64; };
struct nvn_texdesc { int format = 4, target = 0; unsigned width = 4, height = 4, stride = 16; bool nx_gob = false; };
struct nvn_tex { uint64_t gpu = 0; Layout L{}; nvn_texdesc d{}; };
struct NVNcopyRegion { int xoffset, yoffset, zoffset, width, height, depth; };
static bool linear_storage = true, part_switch = true;
static unsigned tiles_h = 0, tiles_d = 0;
static int block_px = 1;
[[maybe_unused]] static bool env_on_or(const char* name, int) { CHECK(std::string(name) == "RX_VK_TEXELS_PART"); return part_switch; }
enum { NVN_TEXTURE_TARGET_1D = 1, NVN_TEXTURE_TARGET_1D_ARRAY, NVN_TEXTURE_TARGET_3D };
struct Texture {
    uint64_t gpu = 0, guest_size = 0, upload_gen = 0, checked_epoch = 9, last_written = 0, gpu_gen = 0, gpu_draw_value = 0;
    uint32_t id = 0;
    bool vw_listed = false, gpu_written = false, uploaded = false;
    FlushLeft vw_left;
};
static std::map<int, std::unique_ptr<Texture>> textures;
static std::multimap<uint64_t, Texture*> by_gpu;
static void retire_cancel_remapped(uint64_t, uint64_t) {}
static bool flushable(const Texture&) { return true; }
@LIST@
static uint64_t memory_generation() { return 5; }
[[maybe_unused]] static void watch_tex(Texture*, const char*) {}
template <class... A> static void logf(const char*, A...) {}
static std::function<void()> during_copy;
enum class Flushed { No, Part, Kept, All };   // (what each means for the texture: tests/test_flush_parts.py)
static Flushed flush_texture(Texture&, const std::vector<FlushLeft::Range>&) { return during_copy(), Flushed::All; }
[[maybe_unused]] static bool memory_verify_on() { return false; }   // (RX_VK_VERIFY_WRITES)
[[maybe_unused]] static void verify_uploaded(const Texture&) {}
static std::vector<uint8_t> memory(4096);
struct Host {
    static uint64_t gpu_guest(uint64_t gpu) { return gpu + 0x100000; }
    static uint64_t tex_level_offset(const nvn_texdesc*, unsigned) { return 0; }
    static void tex_level_tiles(const nvn_texdesc*, unsigned, unsigned* th, unsigned* td) { *th = tiles_h, *td = tiles_d; }
    static uint32_t tex_linear_stride(const nvn_texdesc* d) { return d->stride; }
    static void gpu_write(uint64_t gpu, const void* p, uint32_t n) {
        if (gpu + n > memory.size()) return void(failures++);
        std::memcpy(&memory[gpu], p, n);
    }
    static void gpu_read(uint64_t gpu, void* p, uint32_t n) { std::memcpy(p, &memory[gpu], n); }
} the_host;
static Host* host = &the_host;
static int nvn_block_size(int format, int* bw, int* bh) { return *bw = *bh = block_px, format; }
static bool nvn_tex_is_linear(const nvn_texdesc*) { return linear_storage; }
static std::vector<std::string> notes;
static void guest_cpu_wrote(uint64_t gpu, uint64_t n) { notes.push_back("shadows " + std::to_string(gpu) + "+" + std::to_string(n)); }
static void memory_stamp(uint64_t guest, uint64_t n) { notes.push_back("stamp " + std::to_string(guest - 0x100000) + "+" + std::to_string(n)); }
static void texture_texels_written(const nvn_tex* t, const TexelRuns& wrote);
static bool texture_read_texels(const nvn_tex*, unsigned, unsigned, const NVNcopyRegion*, uint8_t*, uint64_t, uint64_t, bool,
                                bool bookkeeping = true, TexelRuns* wrote = nullptr);
static @EVER@
static @FLUSH@
static @READ@
static @WRITTEN@
static Texture* add(int id, uint64_t gpu, uint64_t size) {   // (drawn by the GPU, and listed)
    Texture* t = (textures[id] = std::make_unique<Texture>()).get();
    t->gpu = gpu, t->guest_size = size, t->id = (uint32_t)id, t->gpu_written = true;
    vw_note(*t);
    by_gpu.emplace(gpu, t);
    return t;
}
/// A write of region r into a texture of gob rows: every byte that changed is in its runs, and *bytes is how much they hold
static TexelRuns runs_of(const nvn_tex& t, const NVNcopyRegion& r, unsigned layer, uint64_t* bytes) {
    memory.assign(t.gpu + t.L.size, 0);
    std::vector<uint8_t> texels(t.L.size, 0xFF);   // (no region is larger than the texture)
    TexelRuns runs;
    CHECK(texture_read_texels(&t, 0, layer, &r, texels.data(), 0, 0, true, false, &runs));
    size_t outside = 0, changed = 0;
    for (uint64_t i = 0, k = 0; i < t.L.size; i++) {
        if (!memory[t.gpu + i]) continue;
        changed++;
        while (k < runs.size() && runs[k].second <= i) k++;
        outside += k == runs.size() || i < runs[k].first;
    }
    CHECK(changed && !outside);
    *bytes = 0;
    for (const auto& [a, b] : runs) {
        *bytes += b - a;
        CHECK(a < b && b <= t.L.size);
    }
    return runs;
}
static void clear() { by_gpu.clear(), textures.clear(), vw.clear(), notes.clear(); }
int main() {
    {   // a drawn texture is known while its image is copied, and after a part of it was
        const Texture* a = add(1, 0x10000, 0x4000);
        int copies = 0;
        during_copy = [&] {
            copies++;
            CHECK(texture_gpu_written_ever(0x10000, 0x4000));   // (a WriteTexels now waits)
        };
        CHECK(texture_flush_to_guest(0x10000, 0x1000) == 1);   // (its first page: the rest is only in the image, and listed)
        CHECK(a->gpu_written);
        CHECK(!vw.empty());
        CHECK(texture_gpu_written_ever(0x12000, 0x100));
        CHECK(texture_flush_to_guest(0x10000, 0x4000) == 1);
        CHECK(copies == 2);
        CHECK(!a->gpu_written && vw.empty());
        CHECK(!texture_gpu_written_ever(0x20000, 0x4000));   // (never drawn there: no wait)
    }
    // a texture in a virtual pool always waits
    CHECK(texture_gpu_written_ever(1ull << 40, 0x100));
    CHECK(texture_gpu_written_ever((1ull << 40) + 0x123456000, 0x4000));
    {   // the texels are written, their bookkeeping only where the caller does not do it
        clear();
        const Texture* a = add(1, 256, 64);
        const nvn_tex t{256};
        const NVNcopyRegion r{0, 0, 0, 4, 4, 1};
        std::vector<uint8_t> texels(64, 7), back(64);
        CHECK(texture_read_texels(&t, 0, 0, &r, texels.data(), 0, 0, true, false));
        CHECK(std::equal(texels.begin(), texels.end(), memory.begin() + 256));
        CHECK(notes.empty());
        CHECK(a->gpu_written);
        texture_texels_written(&t, {{0, 16}});   // (the render thread's job; whole: the GPU drew it)
        CHECK((notes == std::vector<std::string>{"shadows 256+64", "stamp 256+64"}));
        CHECK(!a->gpu_written && a->checked_epoch == 0);
        notes.clear();
        CHECK(texture_read_texels(&t, 0, 0, &r, texels.data(), 0, 0, true, true));
        CHECK(notes.size() == 2);
        notes.clear();
        CHECK(texture_read_texels(&t, 0, 0, &r, back.data(), 0, 0, false, true));   // (a read)
        CHECK(back == texels);
        CHECK(notes.empty());
    }
    {   // nothing copied is told to the caller
        clear();
        nvn_tex t{256};
        const NVNcopyRegion r{0, 0, 0, 4, 4, 1};
        uint8_t texels[64] = {};
        CHECK(!texture_read_texels(nullptr, 0, 0, &r, texels, 0, 0, true, true));
        CHECK(!texture_read_texels(&t, 0, 0, nullptr, texels, 0, 0, true, true));
        t.d.format = 0;   // (no block size known)
        CHECK(!texture_read_texels(&t, 0, 0, &r, texels, 0, 0, true, true));
        CHECK(notes.empty());
    }
    {   // only what the write touched is taken as written: a cell of a 5120x5120 BC4 atlas (blocks of 16 gobs)
        clear(), linear_storage = false, block_px = 4, tiles_h = 4;
        const uint64_t size = 160ull * 8192 * 10;   // (160 gobs wide, 1280 rows of blocks: 10 rows of 128)
        nvn_tex t{8192, {size, size}, {8, 0, 5120, 5120, 0, false}};
        uint64_t bytes = 0;
        for (const bool nx : {false, true}) {
            t.d.nx_gob = nx;
            CHECK((runs_of(t, {256, 512, 0, 256, 256, 1}, 0, &bytes) == TexelRuns{{160 * 8192 + 8 * 8192, 160 * 8192 + 16 * 8192}}));
            CHECK(bytes == 65536);
            CHECK(runs_of(t, {4, 508, 0, 260, 8, 1}, 0, &bytes).size() == 2);   // (over an edge of a row of blocks)
            CHECK(runs_of(t, {0, 0, 0, 5120, 5120, 1}, 0, &bytes).size() == 1 && bytes == size);
        }
        Texture* a = add(1, 8192, size);
        a->gpu_written = false;
        texture_texels_written(&t, {{65536, 131072}, {1 << 20, (1 << 20) + 8192}});
        CHECK((notes == std::vector<std::string>{"shadows 73728+65536", "stamp 73728+65536", "shadows 1056768+8192", "stamp 1056768+8192"}));
        CHECK(a->checked_epoch == 0);
        const std::vector<std::string> all{"shadows 8192+" + std::to_string(size), "stamp 8192+" + std::to_string(size)};
        notes.clear(), texture_texels_written(&t, {});   // (not known)
        CHECK(notes == all);
        notes.clear(), a->gpu_written = true, texture_texels_written(&t, {{0, 8192}});
        CHECK(notes == all && !a->gpu_written);
        notes.clear(), part_switch = false, texture_texels_written(&t, {{0, 8192}});
        CHECK(notes == all);
        part_switch = true;
        // a layer of an array, slices in blocks of two, and a linear texture
        tiles_h = 1, block_px = 1;
        nvn_tex l{4096, {4 * 8192, 8192}, {4, 0, 64, 32, 0, false}};   // (4 gobs wide, 2 rows of blocks of 2)
        CHECK((runs_of(l, {16, 0, 1, 16, 8, 2}, 1, &bytes) == TexelRuns{{2 * 8192 + 1024, 2 * 8192 + 2048}, {3 * 8192 + 1024, 3 * 8192 + 2048}}));
        tiles_d = 1;
        nvn_tex v{4096, {4 * 8192, 4 * 8192}, {4, NVN_TEXTURE_TARGET_3D, 64, 32, 0, false}};
        CHECK(!runs_of(v, {16, 0, 1, 16, 32, 2}, 0, &bytes).empty() && bytes < v.L.size);
        linear_storage = true;
        nvn_tex s{4096, {65536, 65536}, {4, 0, 256, 64, 1024, false}};
        CHECK((runs_of(s, {64, 2, 0, 32, 2, 1}, 0, &bytes) == TexelRuns{{2 * 1024 + 256, 3 * 1024 + 384}}));
    }
    if (!failures) std::puts("PASS: the texture side of a WriteTexels that does not wait");
    return failures != 0;
}
"""

# (what is wrong, the piece, from, to): each must fail
MUTANTS = [
    ("the render thread's write waits for the GPU too", "WRITE", "if (no_wait && !gpu_wrote) {", "finish();\n    if (no_wait && !gpu_wrote) {"),
    ("the write's bookkeeping is never queued", "WRITE", "texels_written_job(t, std::move(wrote));", "(void)0;"),
    ("a texture written back before does not wait", "WRITE", "if (no_wait && !gpu_wrote) {", "(void)gpu_wrote;\n    if (no_wait) {"),
    ("only a drawn texture waits", "WRITE", "memory_writeback_ever(host->gpu_guest(t->gpu), t->L.size) ||", ""),
    ("a texture the GPU drew does not wait", "WRITE", "texture_gpu_written_ever(t->gpu, t->L.size)", "false"),
    ("no wait without the render thread either", "WRITE", " && async_on()", ""),
    ("the bookkeeping runs without replay_mu", "CASE", "std::lock_guard lk(replay_mu);", ""),
    ("a first write-back in between is not logged", "CASE", "memory_writeback_ever(guest, j.tex.L.size)", "false"),
    ("a GPU write in place is logged as a write-back", "CASE", "pools_mirrored() && ", ""),
    ("a virtual pool's texture not known", "EVER", "return true;", "return false;"),
    ("the bookkeeping done on the game's thread all the same", "READ", "if (write && bookkeeping) texture_texels_written(t, runs ? *runs : own);",
     "if (write) texture_texels_written(t, own);"),
    ("a write told as nothing copied", "READ", "runs ? *runs : own);\n    return true;", "runs ? *runs : own);\n    return false;"),
    ("what was written is not handed on", "JOB", ", j.wrote = std::move(wrote)", ", (void)wrote"),
    ("a read of a texture the GPU never wrote waits", "READS", "if (no_wait && t && t->gpu &&", "if (no_wait && !t && t->gpu &&"),
    ("a read of a drawn texture does not wait", "READS", " && !texture_gpu_written_ever(t->gpu, t->L.size)", ""),
    ("a read of a drawn texture gives the memory as it was", "READS", "if (drawn) texture_flush_to_guest(t->gpu, t->L.size);", "(void)drawn;"),
    ("every read writes textures back", "READS", "texture_gpu_written_in(t->gpu, t->L.size)", "true"),
    ("a read of a page written back does not wait", "READS", "!memory_writeback_ever(host->gpu_guest(t->gpu), t->L.size) && ", ""),
    ("a row of blocks not begun is not taken", "READ", "(linear || !y || !(yy & ((8u << th) - 1)))", "(linear || !y)"),
    ("the last block of a row left out", "READ", "(((x_hi - 1) >> 6) - (x_lo >> 6) + 1) * block", "(((x_hi - 1) >> 6) - (x_lo >> 6)) * block"),
    ("the layer left out", "READ", "layer_base - t->gpu + first", "first"),
    ("a drawn texture taken in parts", "WRITTEN", "whole = it->second->gpu_written;", "(void)it;"),
    ("all of the texture for every write", "WRITTEN", "whole ? all : wrote", "true ? all : wrote"),
    ("the texture still the GPU's after the write", "WRITTEN", "it->second->gpu_written = false, ", ""),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default="clang++")
    args = ap.parse_args()
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    texture = (ROOT / "gpu/vk/vk_texture.cpp").read_text(encoding="utf-8")
    write = block(replay, "void write_texels(const nvn_tex* t, unsigned level,")
    parts = {
        # (the switch read at every call, so one process plays each mode)
        "WRITE": write.replace("static const bool no_wait", "const bool no_wait"),
        "JOB": block(replay, "void texels_written_job(const nvn_tex* t, TexelRuns&& wrote) {"),
        "CASE": block(replay, "case JOB_TEXELS_WRITTEN: {"),
        "LIST": "\n".join([between(texture, "constexpr uint64_t kFlushMax", "#ifndef MKWVK_API_VERSION")] + [
            block(texture, head) for head in ("void vw_forget(const Texture& t) {", "void vw_list(", "void vw_note(")]),
        "EVER": block(texture, "bool texture_gpu_written_ever(uint64_t lo, uint64_t size) {"),
        "FLUSH": block(texture, "int texture_flush_to_guest(uint64_t lo, uint64_t size) {"),
        "READ": block(texture, "bool texture_read_texels("),
        "WRITTEN": block(texture, "void texture_texels_written(const nvn_tex* t, const TexelRuns& wrote) {").replace("static const bool part_on", "const bool part_on"),
        "READS": block(replay, "void read_texels(const nvn_tex* t, unsigned level,").replace("static const bool no_wait", "const bool no_wait"),
    }
    assert "const bool no_wait" in parts["WRITE"], "write_texels has no switch"

    def run(tmp, fixture, name, pieces):
        text = fixture
        for key, code in pieces.items():
            text = text.replace("@" + key + "@", code)
        src, exe = Path(tmp) / (name + ".cpp"), Path(tmp) / (name + ".exe")
        src.write_text(text, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-unused-function",
                        "-Wno-format-security", "-I", str(ROOT / "gpu/vk"), str(src), "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)

    with tempfile.TemporaryDirectory() as tmp:
        for fixture, name in ((REPLAY, "replay"), (TEXTURE, "texture")):
            done = run(tmp, fixture, name, parts)
            print(done.stdout, end="")
            if done.returncode:
                return 1

        def wrong(i):
            what, key, a, b = MUTANTS[i]
            assert parts[key].count(a) == 1, "the mutant's text is not there once: " + what
            fixture = REPLAY if "@" + key + "@" in REPLAY else TEXTURE
            return run(tmp, fixture, "mutant%d" % i, {**parts, key: parts[key].replace(a, b)}).returncode

        with concurrent.futures.ThreadPoolExecutor(4) as pool:   # (each is a compile of its own)
            passed = [m[0] for m, code in zip(MUTANTS, pool.map(wrong, range(len(MUTANTS)))) if not code]
        for what in passed:
            print("FAIL: passes with " + what)
        if passed:
            return 1
        print("PASS: %d ways to get it wrong each fail" % len(MUTANTS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
