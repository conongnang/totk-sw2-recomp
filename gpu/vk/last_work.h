// (TotK NS2E, issue 33) What was sent to the GPU last, for the log of a lost device: a ring of the render passes and dispatches
// recorded, kept on every run. Without RX_VK_CHECKPOINTS a report of a lost device said no program at all, and a driver that
// has no fault address to give left nothing to go by. This says which work had not finished; which of it the GPU was at,
// only the markers say. It costs a few stores a pass or dispatch, and asks the GPU for nothing.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>

namespace last_work {

/// A pass (width > 0: from its first program to its last) or a dispatch (first alone)
struct Item {
    uint64_t value = 0;   // (the timeline's value that says it is done, as far as the recording knew: 0 not known)
    uint64_t frame = 0;
    uint64_t first = 0, last = 0;
    uint32_t width = 0, height = 0, draws = 0;
    uint8_t colours = 0;
    bool depth = false;
};

constexpr uint32_t kItems = 1024;   // (a frame of play has a few hundred)
constexpr uint32_t kLines = 40;     // (the most a report writes)

/// Several threads may note at once: each takes a place of its own. A report reads while others may still write, so an item being
/// written then can come out mixed. It is only printed.
struct Ring {
    Item items[kItems];
    std::atomic<uint32_t> n{0};

    void note(const Item& i) { items[n.fetch_add(1, std::memory_order_relaxed) % kItems] = i; }

    /// Writes the work not done, oldest first: line(text) for each line. done, sent: the timeline's values. known: done was read
    /// from a device that still answered (a lost one may give any number, so more than was sent is not taken either)
    template <class Line>
    void report(uint64_t done, uint64_t sent, bool known, Line&& line) const {
        const uint32_t end = n.load(std::memory_order_relaxed), held = std::min(end, kItems);
        known = known && done <= sent;
        uint32_t open = 0;
        for (uint32_t k = 0; k < held; k++) open += !known || unfinished(items[(end - held + k) % kItems], done);
        char s[256];
        if (known)
            std::snprintf(s, sizeof s, "the GPU finished %llu of %llu submissions' values; %u passes and dispatches recorded since",
                          (unsigned long long)done, (unsigned long long)sent, open);
        else
            std::snprintf(s, sizeof s, "how far the GPU came is not known (%llu sent); the last passes and dispatches recorded",
                          (unsigned long long)sent);
        line(s);
        // (the oldest of the unfinished: the GPU does them in order. Not known: the newest. The same pass many times over is
        // one line with their number)
        uint32_t told = 0;
        const auto write = [&](const Item& i, uint32_t times) {
            char many[24] = "";
            if (times > 1) std::snprintf(many, sizeof many, " (%u times)", times);
            const char* wait = i.value > sent ? ", not sent yet" : "";
            if (i.width)
                std::snprintf(s, sizeof s, "  frame %llu, value %llu%s: pass %ux%u, %u colours%s, %u draws, programs %016llx to %016llx%s",
                              (unsigned long long)i.frame, (unsigned long long)i.value, wait, i.width, i.height, (unsigned)i.colours,
                              i.depth ? " and depth" : "", i.draws, (unsigned long long)i.first, (unsigned long long)i.last, many);
            else
                std::snprintf(s, sizeof s, "  frame %llu, value %llu%s: dispatch of %016llx%s", (unsigned long long)i.frame,
                              (unsigned long long)i.value, wait, (unsigned long long)i.first, many);
            line(s);
        };
        uint32_t lines = 0, times = 0;
        Item at;
        for (uint32_t k = known || held < kLines ? 0 : held - kLines; k < held; k++) {
            const Item i = items[(end - held + k) % kItems];
            if (known && !unfinished(i, done)) continue;
            if (times && same(at, i)) {
                times++;
                continue;
            }
            if (times) write(at, times), told += times, times = 0;
            if (lines == kLines) break;
            at = i, times = 1, lines++;
        }
        if (times) write(at, times), told += times;
        if (known && open > told) {
            std::snprintf(s, sizeof s, "  and %u after them", open - told);
            line(s);
        }
    }

    static bool same(const Item& a, const Item& b) {
        return a.value == b.value && a.frame == b.frame && a.first == b.first && a.last == b.last && a.width == b.width &&
               a.height == b.height && a.draws == b.draws && a.colours == b.colours && a.depth == b.depth;
    }
    static bool unfinished(const Item& i, uint64_t done) { return !i.value || i.value > done; }
};

}   // namespace last_work
