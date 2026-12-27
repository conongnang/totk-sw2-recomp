// (TotK NS2E) Why the game's threads were held for the render thread: the catch-ups by cause (vk_replay.cpp; the log line
// `vk: catch-ups by cause`, beside `vk: the render thread`). Counted always. Kept apart so it is checked without the renderer
// (tests/test_catchup_causes.py).
//
// With the render thread a few of the game's calls wait until everything handed over before them is replayed
// (vk_replay.cpp wait_queue_empty: a catch-up, 5-14 ms at 4K), and some of them for the GPU after it. The render thread's
// line counts them together, so a stretch of slow frames did not say which call did it. Each call that can end there opens
// a Held; the waits inside it are added to its cause. A call that waits for nothing costs one count and two writes of a
// thread-local, no clock.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>

namespace mkwvk {
void logf(const char* fmt, ...);   // (vk_main.cpp)

namespace catchup {

/// The game's calls that can end in a catch-up
enum Cause : int {
    kQueueFinish,       // (nvnQueueFinish: the queue, then the GPU)
    kReadTexels,        // (nvnTextureReadTexels: the queue, then the GPU)
    kWriteTexels,       // (nvnTextureWriteTexels: the same)
    kRemap,             // (nvnMemoryPoolMapVirtual over mapped pages, nvnMemoryPoolFinalize of a virtual pool: the queue)
    kReadback,          // (Buffer/MemoryPoolInvalidateMappedRange of a GPU result: only a submission not recorded whole yet)
    kReadbackTexture,   // (the same in a live texture's storage: the queue)
    kOther,
    kCauses
};
inline constexpr const char* kNames[kCauses] = {
    "nvnQueueFinish", "ReadTexels", "WriteTexels", "MapVirtual or a virtual pool's Finalize", "a readback not recorded yet",
    "a readback in a texture", "others"};
constexpr int64_t kSayNs = 2'000'000;   // (a call held this long is told, on its own thread: once a cause and log line)
constexpr int64_t kGpuNs = 20'000;      // (a wait for a GPU that was done already)

struct Count {
    std::atomic<int64_t> calls{0}, held{0}, waits{0}, queue_ns{0}, gpu_ns{0}, whole_ns{0}, longest_ns{0};
    std::atomic<bool> told{false};
};
inline Count counts[kCauses];
/// (kRemap) The remaps whose texture list had to wait for the render thread, and those where the wait found one the GPU drew
/// there: the others waited to learn that nothing was to be written back (vk_replay.cpp vmap_changing)
inline std::atomic<int64_t> remaps_looked{0}, remaps_found{0};
inline void remap_looked(bool found) { remaps_looked++, remaps_found += found; }

inline int64_t steady_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline int64_t (*now)() = steady_ns;   // (the check's own clock)

/// One call of the game's that may be held, while it runs. gpu and size: what it is about, for its line in the log
class Held {
public:
    explicit Held(Cause c, uint64_t gpu = 0, uint64_t size = 0) : cause_(c), gpu_(gpu), size_(size), outer_(open()) {
        open() = this;
    }
    ~Held() {
        open() = outer_;
        Count& c = counts[cause_];
        c.calls.fetch_add(1, std::memory_order_relaxed);
        if (!from_) return;
        const int64_t whole = now() - from_;
        c.held++, c.waits += waits_, c.queue_ns += queue_ns_, c.gpu_ns += gpu_ns_, c.whole_ns += whole;
        for (int64_t l = c.longest_ns.load(); whole > l && !c.longest_ns.compare_exchange_weak(l, whole);) {}
        if (whole >= kSayNs && !c.told.exchange(true))
            logf("vk: this thread was held %.2f ms by %s %#llx +%#llx: %.2f ms for %lld jobs of the render thread, %.2f ms for the GPU "
                 "(the first of its kind since the last catch-ups line)",
                 whole / 1e6, kNames[cause_], (unsigned long long)gpu_, (unsigned long long)size_, queue_ns_ / 1e6, (long long)jobs_,
                 gpu_ns_ / 1e6);
    }
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
    void cause(Cause c) { cause_ = c; }   // (known only once the call is under way)

private:
    static Held*& open() {
        static thread_local Held* h = nullptr;
        return h;
    }
    friend void queue_waited(int64_t from, int64_t ns, int64_t jobs);
    friend void gpu_waited(int64_t from, int64_t ns);
    Cause cause_;
    uint64_t gpu_, size_;
    Held* outer_;
    int64_t from_ = 0, waits_ = 0, queue_ns_ = 0, gpu_ns_ = 0, jobs_ = 0;   // (from_: its first wait; 0: none yet)
};

/// (the thread that waited) a catch-up of ns, begun at from, for jobs handed over before it
inline void queue_waited(int64_t from, int64_t ns, int64_t jobs) {
    if (Held* h = Held::open()) {
        if (!h->from_) h->from_ = from;
        h->waits_++, h->queue_ns_ += ns, h->jobs_ += jobs;
        return;
    }
    Count& c = counts[kOther];
    c.calls++, c.held++, c.waits++, c.queue_ns += ns, c.whole_ns += ns;
    for (int64_t l = c.longest_ns.load(); ns > l && !c.longest_ns.compare_exchange_weak(l, ns);) {}
}
/// (the thread that waited) the wait for the GPU after it
inline void gpu_waited(int64_t from, int64_t ns) {
    Held* h = Held::open();
    if (!h || ns < kGpuNs) return;
    if (!h->from_) h->from_ = from;
    h->gpu_ns_ += ns;
}

/// The counts since the last line, in words, and from 0 again
inline void line(char* out, size_t cap) {
    size_t at = 0;
    if (cap) out[0] = 0;
    for (int i = 0; i < kCauses; i++) {
        Count& c = counts[i];
        const long long calls = c.calls.exchange(0), held = c.held.exchange(0), waits = c.waits.exchange(0);
        const double queue = c.queue_ns.exchange(0) / 1e6, gpu = c.gpu_ns.exchange(0) / 1e6, whole = c.whole_ns.exchange(0) / 1e6,
                     longest = c.longest_ns.exchange(0) / 1e6;
        c.told = false;
        if (!held || at + 1 >= cap) continue;
        const int n = std::snprintf(out + at, cap - at,
                                    "%s%s %lld (%lld of %lld calls held, %.1f ms in all: %.1f the render thread, %.1f the GPU; the longest %.1f)",
                                    at ? "; " : "", kNames[i], waits, held, calls, whole, queue, gpu, longest);
        if (n > 0) at = at + (size_t)n < cap ? at + (size_t)n : cap - 1;
        if (i != kRemap || at + 1 >= cap) continue;
        const long long looked = remaps_looked.exchange(0), found = remaps_found.exchange(0);
        const int m = std::snprintf(out + at, cap - at, ", of %lld that waited to learn what the GPU drew there %lld found a texture", looked,
                                    found);
        if (m > 0) at = at + (size_t)m < cap ? at + (size_t)m : cap - 1;
    }
    if (!at && cap) std::snprintf(out, cap, "none");
}

}  // namespace catchup
}  // namespace mkwvk
