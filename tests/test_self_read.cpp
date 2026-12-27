// The rules for draws that sample a target they write (gpu/vk/self_read.h); see test_self_read.py
#include <cstdio>

#include "self_read.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) printf("%s:%d: %s\n", __FILE__, __LINE__, #x), failed++; } while (0)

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

int main() {
    images();
    if (!failed) printf("self_read: ok\n");
    return failed != 0;
}
