// depth_twin (gpu/vk/depth_twin.h): which colour views a depth-compare sampler reads through a depth twin, in which depth
// format, and when the twin is copied again. TotK samples its R32_SFLOAT shadow data with a compare sampler; AMD compares
// depth formats only, and the renderer bound nothing there: no shadows. No game, no GPU.
#include "../gpu/vk/depth_twin.h"

#include <cstdio>

namespace {

using namespace depth_twin;

// (the formats are Vulkan's enum values)
static_assert(kR32Sfloat == 100 && kD32Sfloat == 126 && kR16Unorm == 70 && kD16Unorm == 124, "Vulkan's format values");
// (the same bits in both: a float as a float, a 16-bit unorm as a 16-bit unorm)
static_assert(format_for(kR32Sfloat) == kD32Sfloat, "R32_SFLOAT is compared as D32_SFLOAT");
static_assert(format_for(kR16Unorm) == kD16Unorm, "R16_UNORM is compared as D16_UNORM");
static_assert(format_for(37) == kUndefined, "RGBA8 has no twin");
static_assert(format_for(98) == kUndefined, "R32_UINT has no twin");
static_assert(format_for(76) == kUndefined, "R16_SFLOAT has no twin");
static_assert(format_for(kD32Sfloat) == kUndefined, "a depth format needs none");

// (the run's case: program 026cd61b6f4ec08d, a compare sampler over view format 100 on a device that cannot compare it)
static_assert(wanted(kR32Sfloat, true, false), "the shadow data's binding samples a twin");
static_assert(!wanted(kR32Sfloat, false, false), "a plain sampler reads R32_SFLOAT as it is");
static_assert(!wanted(kR32Sfloat, true, true), "a device that compares R32_SFLOAT samples it as it is");
static_assert(!wanted(37, true, false), "a format without a twin is not twinned");

// (copied once, then again only after a write into the colour image)
static_assert(stale(false, 0, 0), "a twin never copied is copied");
static_assert(!stale(true, 5, 5), "a twin copied since the last write is not");
static_assert(stale(true, 5, 6), "a write since the copy copies it again");

}  // namespace

int main() {
    std::puts("depth_twin: ok");
    return 0;
}
