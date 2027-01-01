// The rules for draws that sample a target they write (gpu/vk/self_read.h), and the draw code's own two functions for the ones
// recorded depth first, cut out of vk_draw.cpp; see test_self_read.py
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "self_read.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) printf("%s:%d: %s\n", __FILE__, __LINE__, #x), failed++; } while (0)

// ---- what the two functions take from the renderer
enum { NVN_LOGIC_OP_COPY = 3, NVN_LOGIC_OP_XOR = 6 };
struct NvnState { struct { int logic_op = NVN_LOGIC_OP_COPY; } color; };
struct Targets { int n = 0; uint32_t width = 3840, height = 2160; VkFormat color_format[8]{}; };
struct DrawArgs { VkQueryPool occ_pool = VK_NULL_HANDLE; };
struct Program { uint64_t key = 0x2d6be690e68c1aafull; bool stores = false; };
static bool writes_memory(const Program& p) { return p.stores; }
struct DynState { VkBool32 dt, dw, st; VkCompareOp dop; int n; VkBool32 en[8]; VkColorComponentFlags wm[8]; };
struct CmdBound { DynState dyn{}; };
static CmdBound& bound() { static CmdBound b; return b; }
static bool g_self_read_depth_first = true;
static int64_t st_depth_first = 0;
static int g_logged = 0;
static void logf(const char*, ...) { g_logged++; }
// the command buffer's state, as the driver would have it
struct Gpu { VkBool32 dw; VkCompareOp dop; VkColorComponentFlags wm[8]; } gpu;
static void vkCmdSetColorWriteMaskEXT(VkCommandBuffer, uint32_t first, uint32_t n, const VkColorComponentFlags* m) { for (uint32_t i = 0; i < n; i++) gpu.wm[first + i] = m[i]; }
static void vkCmdSetDepthWriteEnable(VkCommandBuffer, VkBool32 on) { gpu.dw = on; }
static void vkCmdSetDepthCompareOp(VkCommandBuffer, VkCompareOp op) { gpu.dop = op; }

/* DEPTH_FIRST */

/* DEPTH_FIRST_STATE */

static void images() {
    using namespace self_read;
    // which images: TotK's G-buffer as targets, and a picture sampled first that may be drawn into later
    CHECK(wanted(true, true, false, true, 1, 1, 1));
    CHECK(wanted(true, true, false, true, 1, 6, 4));
    CHECK(wanted(false, true, false, true, 1, 1, 1));
    // not: textures with mips or layers, the game's compressed ones, depth, multisampled and 3D ones
    CHECK(!wanted(false, true, false, true, 1, 9, 1) && !wanted(false, true, false, true, 1, 1, 6));
    CHECK(!wanted(true, true, true, true, 1, 1, 1) && !wanted(true, false, false, true, 1, 1, 1));
    CHECK(!wanted(true, true, false, true, 4, 1, 1) && !wanted(true, true, false, false, 1, 1, 1));

    const auto make = [](Ways w, VkFormat f, VkImageCreateFlags flags, Chain& c) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.format = f, ci.flags = flags, ci.usage = usage(w);
        chain(w, ci, c);
        return ci;
    };
    {   // nothing asked: as before
        Chain c;
        const VkImageCreateInfo ci = make({}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, c);
        CHECK(!ci.pNext && !ci.usage);
    }
    {   // AMD's Windows driver: the usage bit alone
        Chain c;
        const VkImageCreateInfo ci = make({true, false, false}, VK_FORMAT_R32_SFLOAT, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, c);
        CHECK(!ci.pNext && ci.usage == VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT);
    }
    {   // RADV: told outright
        Chain c;
        const VkImageCreateInfo ci = make({true, true, false}, VK_FORMAT_R32_SFLOAT, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, c);
        const auto* k = (const VkImageCompressionControlEXT*)ci.pNext;
        CHECK(k == &c.control && k->sType == VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT && k->flags == VK_IMAGE_COMPRESSION_DISABLED_EXT && !k->pNext);
    }
    {   // the test switch, over both: a list of the format and its sRGB twin, what was in the chain kept
        Chain c;
        const VkImageCreateInfo ci = make({true, true, true}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, c);
        const auto* l = (const VkImageFormatListCreateInfo*)ci.pNext;
        CHECK(l == &c.list && l->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO && l->pNext == &c.control);
        CHECK(l->viewFormatCount == 2 && l->pViewFormats[0] == VK_FORMAT_R8G8B8A8_UNORM && l->pViewFormats[1] == VK_FORMAT_R8G8B8A8_SRGB);
        Chain one;
        make({false, false, true}, VK_FORMAT_R32_SFLOAT, VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, one);
        CHECK(one.list.viewFormatCount == 1 && one.formats[0] == VK_FORMAT_R32_SFLOAT);
        Chain none;   // (a list needs the mutable flag)
        CHECK(!make({false, false, true}, VK_FORMAT_R32_SFLOAT, 0, none).pNext);
    }
}

/// A soft ground material: colours at 0 and 1, the linear depth at 2; it samples 0 and 2, writes all three and the depth buffer
struct Scene {
    Program p; NvnState s; Targets at; DrawArgs d;
    uint16_t samples = 0b101, writes = 0b111 | 1 << 8;
    Scene() {
        at.n = 3;
        at.color_format[0] = VK_FORMAT_R8G8B8A8_UNORM, at.color_format[1] = VK_FORMAT_A2B10G10R10_UNORM_PACK32, at.color_format[2] = VK_FORMAT_R32_SFLOAT;
        DynState& y = bound().dyn;
        y = {};
        y.dt = y.dw = VK_TRUE, y.dop = VK_COMPARE_OP_LESS_OR_EQUAL, y.n = 3;
        y.wm[0] = 0xF, y.wm[1] = 0x7, y.wm[2] = 0x1;
        gpu.dw = y.dw, gpu.dop = y.dop, memcpy(gpu.wm, y.wm, sizeof gpu.wm);
    }
    bool twice() { return draw_depth_first(p, s, at, d, samples, writes); }
};
static void depth_first_draws() {
    g_self_read_depth_first = true;
    { Scene x; CHECK(x.twice() && st_depth_first == 1 && g_logged == 1); }
    { Scene x; bound().dyn.dop = VK_COMPARE_OP_GREATER_OR_EQUAL; CHECK(x.twice() && st_depth_first == 2 && g_logged == 1); }
    g_self_read_depth_first = false;
    { Scene x; CHECK(!x.twice()); }
    g_self_read_depth_first = true;
    // terrain samples the linear depth but no colour it writes; another material a colour but not the linear depth
    { Scene x; x.samples = 0b100; CHECK(!x.twice()); }
    { Scene x; x.samples = 0b001; CHECK(!x.twice()); }
    { Scene x; x.writes &= ~0b001; CHECK(!x.twice()); }
    { Scene x; x.samples = 0; CHECK(!x.twice()); }
    // whatever could come out different when drawn twice
    { Scene x; bound().dyn.en[1] = VK_TRUE; CHECK(!x.twice()); }
    { Scene x; x.writes &= ~0b010, bound().dyn.en[1] = VK_TRUE; CHECK(x.twice()); }   // (a slot it does not write)
    { Scene x; x.s.color.logic_op = NVN_LOGIC_OP_XOR; CHECK(!x.twice()); }
    { Scene x; bound().dyn.st = VK_TRUE; CHECK(!x.twice()); }
    { Scene x; bound().dyn.dt = VK_FALSE; CHECK(!x.twice()); }
    { Scene x; bound().dyn.dw = VK_FALSE; CHECK(!x.twice()); }
    { Scene x; bound().dyn.dop = VK_COMPARE_OP_LESS; CHECK(!x.twice()); }
    { Scene x; bound().dyn.dop = VK_COMPARE_OP_ALWAYS; CHECK(!x.twice()); }
    { Scene x; x.d.occ_pool = (VkQueryPool)(uintptr_t)1; CHECK(!x.twice()); }
    { Scene x; x.p.stores = true; CHECK(!x.twice()); }
    { Scene x; x.samples |= 1 << 8; CHECK(!x.twice()); }   // (it samples the depth buffer its first draw writes)

    // the states at each of its two draws, and after them the ones the next draw takes for set
    Scene x;
    const Gpu own = gpu;
    depth_first_state(VK_NULL_HANDLE, 0);
    CHECK(!gpu.wm[0] && !gpu.wm[1] && !gpu.wm[2] && gpu.dw && gpu.dop == VK_COMPARE_OP_LESS_OR_EQUAL);
    depth_first_state(VK_NULL_HANDLE, 1);
    CHECK(!memcmp(gpu.wm, own.wm, sizeof gpu.wm) && !gpu.dw && gpu.dop == VK_COMPARE_OP_EQUAL);
    depth_first_state(VK_NULL_HANDLE, 2);
    CHECK(!memcmp(&gpu, &own, sizeof gpu));
}

// Mesa's driver for Intel's integrated GPUs drops whole draws before 26.2.8, and 26.3.0 and 26.3.1: a second draw dropped is a hole
static void mesa_drops() {
    using self_read::drops_draws;
    constexpr VkDriverId anv = VK_DRIVER_ID_INTEL_OPEN_SOURCE_MESA;
    constexpr VkPhysicalDeviceType igpu = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, card = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    const auto v = [](uint32_t major, uint32_t minor, uint32_t patch) { return VK_MAKE_API_VERSION(0, major, minor, patch); };
    CHECK(drops_draws(anv, igpu, v(25, 3, 9)) && drops_draws(anv, igpu, v(26, 1, 99)) && drops_draws(anv, igpu, v(26, 2, 7)));
    CHECK(!drops_draws(anv, igpu, v(26, 2, 8)) && !drops_draws(anv, igpu, v(26, 2, 20)));
    CHECK(drops_draws(anv, igpu, v(26, 3, 0)) && drops_draws(anv, igpu, v(26, 3, 1)));
    CHECK(!drops_draws(anv, igpu, v(26, 3, 2)) && !drops_draws(anv, igpu, v(26, 4, 0)) && !drops_draws(anv, igpu, v(27, 0, 0)));
    // not: Arc cards, Intel's Windows driver (its version is counted another way), other GPUs' Mesa drivers
    CHECK(!drops_draws(anv, card, v(26, 2, 7)));
    CHECK(!drops_draws(VK_DRIVER_ID_INTEL_PROPRIETARY_WINDOWS, igpu, 101u << 14 | 9175u) && !drops_draws(VK_DRIVER_ID_MESA_RADV, igpu, v(26, 2, 7)));
}

int main() {
    images();
    mesa_drops();
    depth_first_draws();
    if (!failed) printf("self_read: ok\n");
    return failed != 0;
}
