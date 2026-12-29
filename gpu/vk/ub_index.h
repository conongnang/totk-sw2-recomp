// Which uniform updates (UPDATE_UB) reach a range of guest memory, without walking them all.
//
// vk_replay.cpp keeps the updates of every submission still in flight in one list, oldest first. A buffer bound over some
// of them gets a copy with their bytes in, and the others must be known to have none. The caches in front of that list are
// keyed on its generation, which each update changes, so a stream that alternates updates and draws walked the whole list
// again for nearly every such buffer: TotK makes 500 to 800 updates a frame in heavy places, two or three frames' worth
// are pending, and the walks were about 12 ms of a 20 ms frame on a Ryzen 7 9800X3D (issue 29).
//
// Here each update is noted under the 1 KB blocks it writes. A block's notes are a chain from the newest to the oldest, so
// a lookup reads the chains of the range's own blocks, one or two for most uniform buffers. A note whose bytes in the block
// a newer update writes whole is taken out of the chain (its update cannot show there), so the updates of one place, made
// again and again, stay one note long. Dropping the oldest update only moves the mark below which a note counts as gone.
//
// Threads: the replay thread's alone, as the list is. Background threads read no updates at all (ub_thread_off).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mkwvk {

class UbIndex {
public:
    static constexpr int kShift = 10;
    static constexpr uint64_t kBlock = uint64_t{1} << kShift;

    /// How many 1 KB blocks [addr, addr + n) reaches into (n > 0, no wrap)
    static uint64_t blocks(uint64_t addr, uint64_t n) { return ((addr + n - 1) >> kShift) - (addr >> kShift) + 1; }

    /// The list's new last update writes [dst, dst + n) (n > 0)
    void push(uint64_t dst, uint64_t n) {
        const uint64_t end = n > UINT64_MAX - dst ? UINT64_MAX : dst + n, seq = seq_next++;
        for (uint64_t b = dst >> kShift, last = (end - 1) >> kShift; b <= last; b++) {
            const uint64_t at = b << kShift;
            const uint32_t lo = dst > at ? (uint32_t)(dst - at) : 0, hi = (uint32_t)std::min<uint64_t>(end - at, kBlock);
            uint64_t& head = heads[slot(b)];
            // (the older notes of this block that lie inside the new one: out of the chain)
            for (uint64_t* link = &head; *link > gone;) {
                Note& o = note(*link);
                if (o.block == b && o.lo >= lo && o.hi <= hi) *link = o.older;
                else link = &o.older;
            }
            if (next - gone > ring.size()) grow();
            note(next) = {b, head, seq, lo, hi};
            head = next++;
        }
    }
    /// The list lost its oldest update
    void pop() {
        while (gone + 1 < next && note(gone + 1).seq == seq_first) gone++;
        seq_first++;
    }
    /// The list was changed another way: made again from it (each(push) calls push(dst, n) for each update, oldest first)
    template <class F> void rebuild(F&& each) {
        gone = next - 1, seq_first = seq_next;
        each(*this);
    }
    /// Whether an update reaches [addr, addr + n), of those from the list's place `first` on (n > 0, no wrap)
    bool touches(uint64_t addr, uint64_t n, size_t first) const {
        bool any = false;
        look(addr, n, first, [&](const Note&, uint32_t, uint32_t) { return any = true; });
        return any;
    }
    /// The places in the list, oldest first, of the updates that show in [addr, addr + n): applied in that order they give
    /// what applying every update does (n > 0, no wrap)
    void collect(uint64_t addr, uint64_t n, size_t first, std::vector<size_t>& out) const {
        out.clear();
        // (a block whose bytes of the range one update writes whole: nothing older shows in it)
        look(addr, n, first, [&](const Note& o, uint32_t lo, uint32_t hi) {
            out.push_back((size_t)(o.seq - seq_first));
            return o.lo <= lo && o.hi >= hi;
        });
        if (out.size() < 2) return;
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
    }

private:
    struct Note {
        uint64_t block = 0;
        uint64_t older = 0;       // (the note before it in its chain)
        uint64_t seq = 0;         // (its update: the list's first is seq_first)
        uint32_t lo = 0, hi = 0;  // (the bytes of the block it writes)
    };
    static constexpr int kSlotBits = 12;
    std::vector<uint64_t> heads = std::vector<uint64_t>(size_t{1} << kSlotBits);   // (a chain's newest note; two blocks may share one)
    std::vector<Note> ring = std::vector<Note>(4096);   // (note i at i & (size - 1))
    uint64_t next = 1, gone = 0;   // (notes gone + 1 to next - 1 count)
    uint64_t seq_first = 0, seq_next = 0;

    static size_t slot(uint64_t block) { return (size_t)((block * 0x9e3779b97f4a7c15ull) >> (64 - kSlotBits)); }
    Note& note(uint64_t i) { return ring[i & (ring.size() - 1)]; }
    const Note& note(uint64_t i) const { return ring[i & (ring.size() - 1)]; }
    void grow() {
        std::vector<Note> to(ring.size() * 2);
        for (uint64_t i = gone + 1; i < next; i++) to[i & (to.size() - 1)] = note(i);
        ring.swap(to);
    }
    /// f(note, lo, hi) for each note that reaches the range, a block's newest first; lo and hi: the range's bytes of that
    /// block. True ends that block
    template <class F> void look(uint64_t addr, uint64_t n, size_t first, F&& f) const {
        const uint64_t end = addr + n, from = seq_first + first;
        for (uint64_t b = addr >> kShift, last = (end - 1) >> kShift; b <= last; b++) {
            const uint64_t at = b << kShift;
            const uint32_t lo = addr > at ? (uint32_t)(addr - at) : 0, hi = (uint32_t)std::min<uint64_t>(end - at, kBlock);
            for (uint64_t i = heads[slot(b)]; i > gone;) {
                const Note& o = note(i);
                if (o.seq < from) break;
                if (o.block == b && o.lo < hi && o.hi > lo && f(o, lo, hi)) break;
                i = o.older;
            }
        }
    }
};

} // namespace mkwvk
