// (TotK NS2E, issue 21) Draws that sample a target they write: how the images they do it with are made, and which of them are
// recorded depth first. The rules, kept apart so that game-free tests can run them (tests/test_self_read.py) and the probe can
// make its images by them on a real GPU (gpu/vk/tests/self_read_probe.cpp).
//
// TotK's ground and floor materials sample the G-buffer they are drawn into, each fragment at its own pixel. The renderer
// attaches and samples a colour target in VK_IMAGE_LAYOUT_GENERAL. AMD's GPUs keep a colour target compressed in blocks of 256
// bytes (8x8 pixels at 32 bits a pixel). While a draw writes some pixels of a compressed block, its texture reads of the
// others can find the whole block as noise (shown by the probe), most likely as the block's data and its compression's keys are
// not written as one. Such noise shows wherever two triangles of one draw meet in a block, and that is what the report's
// pictures show: purple 8x8 squares where materials blend, and dotted lines along the terrain's triangle edges. No pixel has
// to be drawn twice for it, so no order of the draw's triangles mends it.
//
// On an RX 6800 the driver leaves an image of VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT without a list of its formats uncompressed, and
// every colour image here is one: no noise. The same image with a list of its formats shows it. From RDNA 3 all formats share
// the compression's encoding, so the flag need not turn it off (Mesa's radv_image.c has it so: "All formats are compatible on
// GFX11"). That fits a report from an RX 7900 XTX. NOT SHOWN: that AMD's Windows driver does the same there, and that what is
// below mends it on such a card; the probe run on one would say.
//
// So with AMD's drivers an image that can be such a target is made uncompressed, by whichever of these the driver has:
//   - VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT (VK_EXT_attachment_feedback_loop_layout). On AMD's Windows driver the bit
//     alone does it, in GENERAL too: no layout to track and nothing to decompress (the probe, RX 6800, 26.10.1).
//   - VK_IMAGE_COMPRESSION_DISABLED_EXT (VK_EXT_image_compression_control), which says just that. Mesa's RADV has it, and
//     there the bit alone would not do: by its source it decides by the layout. Not run here.
//
// depth_first: TotK Recomp's (runtime/vk_exec_draw.c depth_first, runtime/vk_pipeline.c vk_pipeline_depth_first, 07058f9e by
// La2o): Copyright (c) 2026 Valiantsin Dzerakh (MIT, LICENSE-MIT)
#pragma once
#include <cstdint>

#include <vulkan/vulkan_core.h>

namespace self_read {

/// What the device was made with (vk_main.cpp), and RX_VK_TARGET_COMPRESS. All false: the images are made as before
struct Ways {
    bool usage = false;      // (the feedback loop usage bit)
    bool control = false;    // (compression control: disabled)
    bool compress = false;   // (a test: a list of the image's formats, which lets RDNA 2 and older compress it as RDNA 3 does)
};

/// Whether an image may be such a target: a colour image of one level and one layer, uncompressed in the game's memory. as_target:
/// the game asked for it as one. Else it was sampled first, and may still be drawn into later
constexpr bool wanted(bool as_target, bool colour, bool texture_blocks, bool two_d, uint32_t samples, uint32_t levels, uint32_t layers) {
    return colour && !texture_blocks && two_d && samples == 1 && (as_target || (levels == 1 && layers == 1));
}

/// The usage bits such an image gets on top of its own
constexpr VkImageUsageFlags usage(const Ways& w) { return w.usage ? VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT : 0; }

/// The structures its create info points to: they must live until the image is made
struct Chain {
    VkImageCompressionControlEXT control{VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT};
    VkImageFormatListCreateInfo list{VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO};
    VkFormat formats[2]{};
};
inline void chain(const Ways& w, VkImageCreateInfo& ci, Chain& c) {
    if (w.control) {
        c.control.flags = VK_IMAGE_COMPRESSION_DISABLED_EXT;
        c.control.pNext = ci.pNext, ci.pNext = &c.control;
    }
    if (w.compress && (ci.flags & VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT)) {
        c.formats[0] = ci.format;
        c.formats[1] = ci.format == VK_FORMAT_R8G8B8A8_UNORM   ? VK_FORMAT_R8G8B8A8_SRGB
                       : ci.format == VK_FORMAT_R8G8B8A8_SRGB ? VK_FORMAT_R8G8B8A8_UNORM
                                                               : VK_FORMAT_UNDEFINED;
        c.list.viewFormatCount = c.formats[1] ? 2 : 1, c.list.pViewFormats = c.formats;
        c.list.pNext = ci.pNext, ci.pNext = &c.list;
    }
}

/// What depth_first asks of a draw. Colour target i is bit i, the depth buffer bit 8
struct Draw {
    uint16_t samples = 0, writes = 0;   // (the pass's targets it samples, and writes)
    uint16_t r32f = 0;                  // (those of R32_SFLOAT: the linear depth)
    bool blends = false, logic_op = false, stencil = false;
    bool depth_test = false, depth_write = false;
    VkCompareOp depth_op = VK_COMPARE_OP_NEVER;
    bool counted = false;   // (an occlusion query counts its samples)
    bool stores = false;    // (it writes memory)
};
/// Whether the draw is recorded twice, its depth alone and then all of it where the depth is equal. TotK's soft materials
/// (shrine floors, ground and rock detail) fade into the colours already there by the distance between their depth and the linear
/// depth at their pixel, and write both. Where two triangles of the draw overlap, the front one may find the depth the back one
/// has just written, a distance near 0, and leaves a dark block. Recorded twice, only the visible fragment writes a pixel, after
/// it read what the draws before left. Terrain samples and writes the linear depth but samples no colour it writes: once.
/// Whatever could come out different when drawn twice is drawn once: blending, stencil, counted samples, stores, another test
constexpr bool depth_first(const Draw& d) {
    const uint16_t own = d.samples & d.writes & 0xFF;
    if (!(own & d.r32f) || !(own & ~d.r32f)) return false;
    if (d.blends || d.logic_op || d.stencil || d.counted || d.stores || (d.samples & 0x100)) return false;
    return d.depth_test && d.depth_write &&
           (d.depth_op == VK_COMPARE_OP_LESS_OR_EQUAL || d.depth_op == VK_COMPARE_OP_GREATER_OR_EQUAL);
}

/// Whether the driver may drop the second of those two draws, which leaves a black hole in the floor: Mesa's driver for Intel's
/// integrated GPUs before 26.2.8, and 26.3.0 and 26.3.1, drops whole draws when the GPU is preempted. There such a draw is recorded
/// once by default. After TotK Recomp's baf831da (runtime/vk_caps.c anv_preempt_bug; the copyright line above). version:
/// driverVersion, which Mesa gives as VK_MAKE_API_VERSION(0, major, minor, patch). Not run here: no such PC
constexpr bool drops_draws(VkDriverId driver, VkPhysicalDeviceType type, uint32_t version) {
    return driver == VK_DRIVER_ID_INTEL_OPEN_SOURCE_MESA && type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU &&
           (version < VK_MAKE_API_VERSION(0, 26, 2, 8) ||
            (version >= VK_MAKE_API_VERSION(0, 26, 3, 0) && version < VK_MAKE_API_VERSION(0, 26, 3, 2)));
}

}   // namespace self_read
