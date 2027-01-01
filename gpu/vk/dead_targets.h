// When the dead transient render targets are looked for between the eviction's passes (vk_texture.cpp texture_frame and
// dead_targets_sweep). tests/test_dead_targets_sweep.py
//
// The game makes a frame's render targets one after another in a scratch heap, so their addresses shift from frame to frame and each
// is a new image here; one whose storage another target has been drawn over from another start since its last use holds nothing
// any more (target_overlap.h) and its image goes back to the target pool. dead_target_sweep_presents has said "every present" since the
// pool's bound grew, but the pass that reads it sits behind texture_frame's `frame_no % 10` and ran every tenth present only:
// a frame's dead targets waited up to nine more presents. In Castle Town's market with the camera turning, 160-290 of them
// (700-830 MB) were alive at a time, every one already drawn over, and ten frames' worth came back to the pool at once.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace mkwvk::dead_targets {

/// The eviction's pass (budget, hold, sweep) runs at every tenth present: texture_frame's own gate
inline constexpr uint64_t kPassEvery = 10;

/// Whether the eviction's pass runs at this present
inline bool pass_due(uint64_t frame_no) { return frame_no % kPassEvery == 0; }

/// Whether the dead targets are looked for at this present, between the passes: every `every` presents (dead_target_sweep_presents;
/// 10 or more leaves them to the pass alone, as before), unless nothing is evicted (RX_VK_NO_EVICT)
inline bool sweep_due(uint64_t frame_no, uint64_t every, bool on) {
    return on && !pass_due(frame_no) && frame_no % std::max<uint64_t>(every, 1) == 0;
}

/// Under the budget the pass lets go only of what was drawn or written over. Every texture the GPU wrote is looked at in each pass, and of the
/// others, thousands that a play only adds to, one part of kSlices: each once in 120 presents, unused for that long before it may go.
/// All of them were put in order and looked at in every pass before: 32 ms on a Core i7-10700K with 15,000 textures after 20 minutes of
/// play (issue 42). Part `pass` of a table's buckets, from the first to one past the last
inline constexpr uint64_t kSlices = 12;
struct Slice { std::size_t from, to; };
inline Slice slice(uint64_t pass, std::size_t buckets) {
    const std::size_t i = (std::size_t)(pass % kSlices);
    return {buckets * i / kSlices, buckets * (i + 1) / kSlices};
}

/// Whether a render target may go as a dead one at present `frame_no`: of one level and layer, unused for `need` presents
/// (dead_target_unused_presents) and the GPU past its last use. Whether another target was drawn over it is target_overlap.h's
inline bool candidate(uint64_t frame_no, uint64_t last_frame, uint64_t need, uint64_t last_value, uint64_t completed, bool single) {
    return single && frame_no - last_frame >= need && last_value <= completed;
}

}  // namespace mkwvk::dead_targets
