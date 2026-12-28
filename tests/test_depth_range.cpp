// (TotK NS2E) gpu/vk/depth_range.h: what a pipeline chains to its viewport state, and what each way of converting the depth range
// does to a far depth. Built and run by tests/test_depth_range.py
#include <cmath>
#include <cstdio>
#include <random>

#include "depth_range.h"

static int bad = 0;
#define CHECK(x) \
    if (!(x)) bad++, std::printf("FAIL: line %d: %s\n", __LINE__, #x)

/// How far a vertex's stored depth moves from one frame to the next, in steps of the depth buffer near 1, beyond what the camera's own
/// move gives: TotK's near and far planes, a cliff 2.5 km away
static double jitter(bool viewport) {
    const double n = 0.1, f = 25000.0, step = std::ldexp(1.0, -24);
    const float a = float(-(f + n) / (f - n)), b = float(-2 * f * n / (f - n));
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> at(2460, 2540);
    double last = 0, sum = 0;
    const int count = 200000;
    for (int i = 0; i < count; i++) {
        const float view = float(-at(rng)), w = -view, z = std::fma(view, a, b);
        volatile float stored;
        if (viewport) {
            volatile float ndc = z / w;
            volatile float half = ndc * 0.5f;
            stored = half + 0.5f;
        } else {
            volatile float added = z + w;
            volatile float half = added * 0.5f;
            stored = half / w;
        }
        const double error = (double(stored) - (f / (f - n) - f * n / (f - n) / double(w))) / step;
        if (i) sum += (error - last) * (error - last);
        last = error;
    }
    return std::sqrt(sum / (count - 1));
}

int main() {
    const depth_range::ClipControl native(true, true), shader(false, true), zero(true, false);
    CHECK(native.next() == &native.info && native.info.negativeOneToOne == VK_TRUE);
    CHECK(native.info.sType == VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_DEPTH_CLIP_CONTROL_CREATE_INFO_EXT && !native.info.pNext);
    CHECK(!shader.next());   // (the vertex stage has converted it: twice would halve it again)
    CHECK(!zero.next());     // (the game's near plane is at 0 already: Vulkan's own range)
    const double by_viewport = jitter(true), in_shader = jitter(false);
    std::printf("a vertex 2.5 km away moves by %.2f steps a frame through the viewport, %.2f through the vertex stage\n", by_viewport, in_shader);
    CHECK(by_viewport < in_shader * 0.75);
    return bad != 0;
}
