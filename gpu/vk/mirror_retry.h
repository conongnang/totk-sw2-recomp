// A pool whose VRAM mirror did not fit the mirrors' budget is asked about again at every part of every recording: at its first binding
// there and at the next part's start (vk_memory.cpp mirror_make). Each time the whole attempt was made before the answer: a sparse
// buffer taken from the spares and given back, the blocks its game pools are in counted afresh. With 2 GB of video memory, where the
// mirrors get 256 MB, that was 336 attempts a frame standing still at Lookout Landing, 3.3 million in a minute's run, all refused. What the
// mirror would take is kept with the refusal instead, and while it still does not fit, that is the answer. Plain rules:
// tests/test_mirror_retry.py
#pragma once

#include <cstdint>

namespace mirror_retry {

/// How many submissions (mirror_epoch: a recording's parts) the kept size stands: the game's pools in the range come and go, and with
/// them what the mirror would take
inline constexpr uint64_t kStands = 64;

struct Refused {
    uint64_t take = 0;    // (bytes the mirror would have taken; 0: not refused)
    uint64_t until = 0;   // (the epoch from which the whole attempt is made again)

    /// Refused at `epoch` a mirror that would take `bytes`
    void note(uint64_t epoch, uint64_t bytes) { take = bytes, until = epoch + kStands; }
    void clear() { take = until = 0; }
    /// Whether the refusal still answers an attempt at `epoch`. fits(bytes): whether the budget has room for that much now
    template <class Fits> bool answers(uint64_t epoch, Fits&& fits) const { return take && epoch < until && !fits(take); }
};

}  // namespace mirror_retry
