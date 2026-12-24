// (TotK NS2E, issue #18) What the CPU reads of Ultrahand's candidate list, for a player's log. The GPU finds the objects
// Ultrahand may take: the vertex stage of the program 713432e014cd6063 writes their pick records' addresses into a 64-byte
// buffer, two in turn, and the game invalidates and reads one each frame while the ability is on
// (docs/totk/branch-ultrahand.md). When all it reads is zeros nothing can be aimed at, and nothing in a player's log said
// so. Here: the buffers that program was given (note_buffer, at its descriptors), each read of one (note_read, at the
// invalidate, after its wait), and what the log says of them: the first read, the first that is not all zeros, and a count
// every kEvery reads. Only for TotK's build; a read costs one relaxed load while the program was never drawn.
// RX_VK_PICK_WATCH=0: nothing noted.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>

namespace pick_watch {

constexpr uint64_t kProgram = 0x713432e014cd6063ull;
constexpr uint64_t kBytes = 64;         // (a list's size)
constexpr uint32_t kBuffers = 8;        // (the game has two; more after a new scene makes its own: the oldest goes)
constexpr uint64_t kEvery = 3600;       // (reads a line: a minute at 60 fps)

/// What a read asks the log to say
enum class Say { kNothing, kFirst, kFirstFound, kCount };

struct Tally {
    uint64_t reads = 0, found = 0, never_written = 0;
};

class Watch {
public:
    /// The program is drawn with the buffer at `gpu`: true when it is a new one
    bool note_buffer(uint64_t gpu) {
        std::lock_guard lk(mu_);
        for (uint32_t i = 0; i < count_.load(std::memory_order_relaxed); i++)
            if (at_[i] == gpu) return false;
        at_[next_++ % kBuffers] = gpu;
        count_.store(std::min(next_, kBuffers), std::memory_order_release);
        return true;
    }
    /// The buffer that the CPU's read of [gpu, gpu + size) takes in whole, 0 for none
    uint64_t buffer_in(uint64_t gpu, uint64_t size) {
        if (!count_.load(std::memory_order_acquire)) return 0;
        std::lock_guard lk(mu_);
        for (uint32_t i = 0; i < count_.load(std::memory_order_relaxed); i++)
            if (at_[i] >= gpu && size >= kBytes && at_[i] - gpu <= size - kBytes) return at_[i];
        return 0;
    }
    /// A read of a buffer: the words it gave, and whether a GPU result ever landed there. *t: the counts for the line
    Say note_read(const uint32_t (&words)[kBytes / 4], bool written, Tally* t) {
        const bool found = std::any_of(std::begin(words), std::end(words), [](uint32_t w) { return w != 0; });
        std::lock_guard lk(mu_);
        const bool first = !all_.reads++, first_found = found && !all_.found;
        all_.found += found, all_.never_written += !written;
        *t = all_;
        return first_found ? Say::kFirstFound : first ? Say::kFirst : all_.reads % kEvery == 0 ? Say::kCount : Say::kNothing;
    }

private:
    std::mutex mu_;
    std::atomic<uint32_t> count_{0};
    uint32_t next_ = 0;
    uint64_t at_[kBuffers]{};
    Tally all_;
};

inline Watch& watch() {
    static Watch w;
    return w;
}

} // namespace pick_watch
