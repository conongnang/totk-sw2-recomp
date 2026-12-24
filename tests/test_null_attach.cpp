// The rules of the dummy attachments for empty colour slots (gpu/vk/null_attach.h); see test_null_attach.py
#include <cstdio>

#include "null_attach.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) printf("%s:%d: %s\n", __FILE__, __LINE__, #x), failed++; } while (0)

int main() {
    using namespace null_attach;
    // TotK's object-ID pass: nothing at slot 0, the RGBA16 picture at slot 1
    const VkFormat ids[8] = {VK_FORMAT_UNDEFINED, VK_FORMAT_R16G16B16A16_UNORM};
    VkFormat out[8];
    const VkFormat* told = formats(true, ids, 2, out);
    CHECK(told == out && told[0] == kFormat && told[1] == VK_FORMAT_R16G16B16A16_UNORM);
    CHECK(ids[0] == VK_FORMAT_UNDEFINED);   // (the renderer's own record of the pass stays as the game has it)
    CHECK(formats(false, ids, 2, out) == ids);
    CHECK(mask(true, ids[0], 0xF) == 0 && mask(true, ids[1], 0xF) == 0xF && mask(false, ids[0], 0xF) == 0xF);
    // a pass with every slot bound, or with none, is told as it is
    const VkFormat full[8] = {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R16G16_SFLOAT};
    CHECK(formats(true, full, 2, out) == full && formats(true, ids, 0, out) == ids);
    // (Link's passes: slots 2 and 4 empty of five)
    const VkFormat body[8] = {VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_UNDEFINED,
                              VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_UNDEFINED, VK_FORMAT_R8_UINT};
    told = formats(true, body, 6, out);
    for (int i = 0; i < 6; i++) CHECK(told[i] == (i == 2 || i == 4 ? kFormat : body[i]));

    // an image serves every pass it covers with its samples, the smallest that does
    const Shape have[4] = {{2560, 1440, 1}, {1280, 720, 1}, {1280, 720, 4}, {4096, 4096, 1}};
    CHECK(find(have, 4, {1280, 720, 1}) == 1);
    CHECK(find(have, 4, {1281, 720, 1}) == 0);
    CHECK(find(have, 4, {640, 360, 4}) == 2);
    CHECK(find(have, 4, {2560, 1441, 1}) == 3);
    CHECK(find(have, 4, {2560, 1440, 4}) == -1);
    CHECK(find(have, 4, {8192, 16, 1}) == -1);
    CHECK(find(have, 0, {16, 16, 1}) == -1);
    if (!failed) printf("null_attach: ok\n");
    return failed != 0;
}
