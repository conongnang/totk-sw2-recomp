// The length a storage buffer is bound with (gpu/vk/storage_range.h; no game, no GPU): a bare pointer's bogus size ends with
// the pool that holds it, a real size stands. Issue #9's second half: the Depths ground black after a play on the surface.
#include "../gpu/vk/storage_range.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %s\n", what), failures++;
}

/// A binding as the pools take it: only a range one pool holds whole is bound
static bool bound(uint64_t addr, uint64_t size, uint64_t pool_end) { return size && addr + size <= pool_end; }

int main() {
    using namespace mkwvk::storage_range;
    // (a play's log: the terrain's vertices at 0x101eba1000, the word after the pointer 0x10301ed9, a pool of 20 MB)
    const uint64_t addr = 0x101eba1000, word = 0x10301ed9, end = 0x101f400000;
    check(word >= kAsk, "the terrain's word is large enough to ask for the pool's end");
    check(!bound(addr, word, end), "as read, the range is not one pool's: nothing was bound");
    const uint64_t n = in_pool(word, end - addr);
    check(bound(addr, n, end), "ended with the pool, it is bound");
    check(n == end - addr, "to the pool's last word, so no vertex is cut off");
    check(in_pool(word, 0x20000000) == word, "a pool that holds it all: as before");
    check(in_pool(0x200000, 0x200000) == 0x200000, "a real size up to the pool's end stands");
    check(in_pool(0x200000, 0x300000) == 0x200000, "a real size stands");
    check(in_pool(word, 0) == word, "no pool: the size stands, and the bind refuses it");
    check(in_pool(word, 0x100003) == 0x100000, "whole words");
    if (!failures) std::printf("PASS: a storage buffer ends with its memory pool\n");
    return failures ? 1 : 0;
}
