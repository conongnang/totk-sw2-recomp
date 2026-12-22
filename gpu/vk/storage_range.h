// The length a single read-only storage buffer is bound with (vk_draw.cpp, the storage descriptors), with no Vulkan here:
// tests/test_storage_range.cpp.
#pragma once
#include <cstdint>

namespace mkwvk::storage_range {

/// From this size on the pool's end is asked for: real sizes past their pool are not seen, and most buffers are smaller
constexpr uint64_t kAsk = 1ull << 20;

/// (TotK NS2E, issue #9 again) A program may pull its data through a bare pointer: the word after it, read as the buffer's
/// size, is another argument. TotK's Depths terrain reads its vertices so, with 0x10301ed9 there (259 MB). A range is bound
/// only where one of the game's memory pools holds all of it, so the ground was drawn where the pool went on that far, and
/// read zeros (a black void under the grass) where the game's heap had put the data in a smaller pool: after a play on the
/// surface, not in a save loaded in the Depths. No buffer reaches past its pool, so the size ends there.
/// room: the bytes from the buffer to its pool's end, 0 where no pool holds it (the size stands and the bind says so)
constexpr uint64_t in_pool(uint64_t size, uint64_t room) {
    return room && size > room ? room & ~3ull : size;
}

}   // namespace mkwvk::storage_range
