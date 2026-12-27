// (TotK NS2E, issue 21) A small Vulkan program that draws triangles which sample the target they write, each pixel once, and
// counts the pixels that read something else than what was there. No game and no window: tests/test_self_read.py --gpu builds
// and runs it. The images are made with the renderer's flags and by its own rules (../self_read.h):
//   as before    the renderer's images without the fix
//   compressible the same with RX_VK_TARGET_COMPRESS=1, which lets RDNA 2 and older compress them as RDNA 3 does
//   the fix      each of the two with RX_VK_SELF_READ_TARGETS as this driver has it
// Ends with 1 when an image with the fix read a wrong pixel, 0 otherwise, 77 when there is nothing to run on.
#define VK_NO_PROTOTYPES
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vulkan/vulkan.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../self_read.h"
#include "self_read_probe_frag.h"   // (made from the .frag and .vert beside this file)
#include "self_read_probe_vert.h"

#define FUNCTIONS(X)                                                                                                            \
    X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties2) X(GetPhysicalDeviceFeatures2) X(GetPhysicalDeviceMemoryProperties) \
    X(EnumerateDeviceExtensionProperties) X(CreateDevice) X(GetDeviceQueue) X(CreateImage) X(GetImageMemoryRequirements)          \
    X(AllocateMemory) X(BindImageMemory) X(CreateImageView) X(CreateBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory)    \
    X(MapMemory) X(CreateShaderModule) X(CreateDescriptorSetLayout) X(CreatePipelineLayout) X(CreateGraphicsPipelines)            \
    X(CreateSampler) X(CreateDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CreateCommandPool)               \
    X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) X(CmdPipelineBarrier2) X(CmdBeginRendering)               \
    X(CmdEndRendering) X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdDraw) X(CmdCopyImageToBuffer)         \
    X(CmdSetViewport) X(CmdSetScissor) X(QueueSubmit) X(QueueWaitIdle) X(DestroyImage) X(DestroyImageView) X(FreeMemory)          \
    X(DestroyPipeline) X(DestroyDescriptorPool)
#define DECLARE(f) static PFN_vk##f vk##f;
FUNCTIONS(DECLARE)
#define OK(x) do { if (const VkResult r_ = (x)) { printf("%s = %d\n", #x, (int)r_); exit(2); } } while (0)

static VkDevice device;
static VkPhysicalDeviceMemoryProperties memory;
static uint32_t memory_type(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < memory.memoryTypeCount; i++)
        if ((bits >> i & 1) && (memory.memoryTypes[i].propertyFlags & want) == want) return i;
    printf("no memory of the kind %#x\n", (unsigned)want);
    exit(2);
}

struct Image { VkImage image; VkDeviceMemory memory; VkImageView attach, sample; };
/// A target as vk_texture.cpp create() makes one, and its views with the usage of what each is for, as make_view does
static Image make_image(VkFormat format, uint32_t size, const self_read::Ways& ways) {
    Image r{};
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = format, ci.extent = {size, size, 1};
    ci.mipLevels = ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | self_read::usage(ways);
    self_read::Chain chain;
    self_read::chain(ways, ci, chain);
    OK(vkCreateImage(device, &ci, nullptr, &r.image));
    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(device, r.image, &need);
    VkMemoryDedicatedAllocateInfo own{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    own.image = r.image;
    const VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &own, need.size,
                                  memory_type(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    OK(vkAllocateMemory(device, &ai, nullptr, &r.memory));
    OK(vkBindImageMemory(device, r.image, r.memory, 0));
    VkImageViewUsageCreateInfo use{VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO};
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, &use};
    vi.image = r.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    use.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    OK(vkCreateImageView(device, &vi, nullptr, &r.attach));
    use.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    OK(vkCreateImageView(device, &vi, nullptr, &r.sample));
    return r;
}
static void drop_image(const Image& i) {
    vkDestroyImageView(device, i.attach, nullptr), vkDestroyImageView(device, i.sample, nullptr);
    vkDestroyImage(device, i.image, nullptr), vkFreeMemory(device, i.memory, nullptr);
}

/// The renderer's full barrier; fresh: an image that was just made goes to GENERAL
static void barrier(VkCommandBuffer cmd, VkImage fresh = VK_NULL_HANDLE) {
    VkMemoryBarrier2 all{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    all.srcStageMask = all.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    all.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT, all.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkImageMemoryBarrier2 to{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    to.srcStageMask = to.dstStageMask = all.srcStageMask, to.srcAccessMask = all.srcAccessMask, to.dstAccessMask = all.dstAccessMask;
    to.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, to.newLayout = VK_IMAGE_LAYOUT_GENERAL, to.image = fresh;
    to.srcQueueFamilyIndex = to.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1, d.pMemoryBarriers = &all, d.imageMemoryBarrierCount = fresh ? 1 : 0, d.pImageMemoryBarriers = &to;
    vkCmdPipelineBarrier2(cmd, &d);
}

struct Push { uint32_t mode, turn, cells, size; };
static int picture(uint32_t x, uint32_t y, uint32_t turn, int channel) {   // (self_read_probe.frag's)
    const uint32_t a = (x / 16 + turn * 7) & 63, b = (y / 16 + turn * 13) & 63;
    return channel == 0 ? 40 + a + (x & 1) : channel == 1 ? 60 + b : channel == 2 ? 90 + ((a + b) & 31) + (y & 1) : 255;
}

struct Format { VkFormat format; const char* name; int channels, slack; };   // (slack: how far its rounding may be off, of 255)
static const Format kFormats[] = {{VK_FORMAT_R8G8B8A8_UNORM, "RGBA8", 4, 1}, {VK_FORMAT_R32_SFLOAT, "R32F", 1, 1},
                                  {VK_FORMAT_A2B10G10R10_UNORM_PACK32, "RGB10A2", 4, 1}, {VK_FORMAT_B10G11R11_UFLOAT_PACK32, "RG11B10F", 3, 6}};

int main(int argc, char** argv) {
    const uint32_t size = (argc > 1 ? (uint32_t)atoi(argv[1]) : 2048u) & ~7u, turns = argc > 2 ? (uint32_t)atoi(argv[2]) : 6, cells = 160;
    const HMODULE lib = LoadLibraryA("vulkan-1.dll");
    if (!lib) return printf("no Vulkan here\n"), 77;
    const auto get = (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(lib, "vkGetInstanceProcAddr");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    VkInstance instance;
    OK(((PFN_vkCreateInstance)get(nullptr, "vkCreateInstance"))(&ici, nullptr, &instance));
#define LOAD(f) if (!(vk##f = (PFN_vk##f)get(instance, "vk" #f))) return printf("no vk%s\n", #f), 77;
    FUNCTIONS(LOAD)

    uint32_t n = 0;
    vkEnumeratePhysicalDevices(instance, &n, nullptr);
    std::vector<VkPhysicalDevice> gpus(n);
    vkEnumeratePhysicalDevices(instance, &n, gpus.data());
    if (gpus.empty()) return printf("no GPU here\n"), 77;
    VkPhysicalDevice gpu = gpus[0];   // (the first discrete one)
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
    for (size_t i = gpus.size(); i--;) {
        vkGetPhysicalDeviceProperties2(gpus[i], &props);
        if (props.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) gpu = gpus[i];
    }
    vkGetPhysicalDeviceProperties2(gpu, &props);
    vkGetPhysicalDeviceMemoryProperties(gpu, &memory);

    // the ways this driver has, as vk_main.cpp create_device asks for them
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> have(n);
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &n, have.data());
    std::vector<const char*> want;
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = f13.synchronization2 = VK_TRUE;
    void** tail = &f13.pNext;
    const auto ask = [&](const char* ext, auto& has, const VkBool32& feature) {
        for (const auto& e : have) {
            if (strcmp(e.extensionName, ext)) continue;
            VkPhysicalDeviceFeatures2 q{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &has};
            vkGetPhysicalDeviceFeatures2(gpu, &q);
            if (!feature) return false;
            want.push_back(ext), *tail = &has, tail = &has.pNext;
            return true;
        }
        return false;
    };
    VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT loop{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT};
    VkPhysicalDeviceImageCompressionControlFeaturesEXT control{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT};
    self_read::Ways fix;
    fix.usage = ask(VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME, loop, loop.attachmentFeedbackLoopLayout);
    fix.control = ask(VK_EXT_IMAGE_COMPRESSION_CONTROL_EXTENSION_NAME, control, control.imageCompressionControl);
    printf("%s, %s %s; the fix: %s%s%s\n", props.properties.deviceName, driver.driverName, driver.driverInfo,
           fix.usage ? "the feedback loop usage bit" : "", fix.usage && fix.control ? ", " : "",
           fix.control ? "compression control" : fix.usage ? "" : "this driver has no way to say it");

    const float one = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};   // (family 0 draws, on every desktop driver)
    qi.queueCount = 1, qi.pQueuePriorities = &one;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13};
    di.queueCreateInfoCount = 1, di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = (uint32_t)want.size(), di.ppEnabledExtensionNames = want.data();
    OK(vkCreateDevice(gpu, &di, nullptr, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, 0, 0, &queue);

    VkShaderModule modules[2];
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = sizeof self_read_probe_vert, mi.pCode = self_read_probe_vert;
    OK(vkCreateShaderModule(device, &mi, nullptr, &modules[0]));
    mi.codeSize = sizeof self_read_probe_frag, mi.pCode = self_read_probe_frag;
    OK(vkCreateShaderModule(device, &mi, nullptr, &modules[1]));
    const VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1, li.pBindings = &binding;
    VkDescriptorSetLayout set_layout;
    OK(vkCreateDescriptorSetLayout(device, &li, nullptr, &set_layout));
    const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1, pi.pSetLayouts = &set_layout, pi.pushConstantRangeCount = 1, pi.pPushConstantRanges = &range;
    VkPipelineLayout layout;
    OK(vkCreatePipelineLayout(device, &pi, nullptr, &layout));
    const VkSamplerCreateInfo smi{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    VkSampler sampler;
    OK(vkCreateSampler(device, &smi, nullptr, &sampler));
    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkCommandPool pool;
    OK(vkCreateCommandPool(device, &cpi, nullptr, &pool));
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = pool, cai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    OK(vkAllocateCommandBuffers(device, &cai, &cmd));
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)size * size * 4, bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer back;
    OK(vkCreateBuffer(device, &bi, nullptr, &back));
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(device, back, &need);
    const VkMemoryAllocateInfo bai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, need.size,
                                   memory_type(need.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                                        VK_MEMORY_PROPERTY_HOST_CACHED_BIT)};
    VkDeviceMemory back_memory;
    OK(vkAllocateMemory(device, &bai, nullptr, &back_memory));
    OK(vkBindBufferMemory(device, back, back_memory, 0));
    const uint8_t* pixels;
    OK(vkMapMemory(device, back_memory, 0, VK_WHOLE_SIZE, 0, (void**)&pixels));

    struct Case { const char* name; self_read::Ways ways; bool fixed; } cases[] = {
        {"as before", {false, false, false}, false}, {"as before, the fix", {fix.usage, fix.control, false}, true},
        {"compressible", {false, false, true}, false}, {"compressible, the fix", {fix.usage, fix.control, true}, true}};
    uint64_t wrong_before = 0, wrong_open = 0, wrong_fixed = 0;
    for (const Format& f : kFormats) for (const Case& c : cases) {
        if (c.fixed && !fix.usage && !fix.control) continue;
        const Image target = make_image(f.format, size, c.ways), read = make_image(VK_FORMAT_R8G8B8A8_UNORM, size, {});
        const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1, dpi.poolSizeCount = 1, dpi.pPoolSizes = &ps;
        VkDescriptorPool sets;
        OK(vkCreateDescriptorPool(device, &dpi, nullptr, &sets));
        VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dai.descriptorPool = sets, dai.descriptorSetCount = 1, dai.pSetLayouts = &set_layout;
        VkDescriptorSet set;
        OK(vkAllocateDescriptorSets(device, &dai, &set));
        const VkDescriptorImageInfo self{sampler, target.sample, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = set, w.descriptorCount = 1, w.descriptorType = ps.type, w.pImageInfo = &self;
        vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);

        VkPipelineShaderStageCreateInfo stages[2]{};
        for (int i = 0; i < 2; i++)
            stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, stages[i].module = modules[i], stages[i].pName = "main",
            stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        const VkPipelineVertexInputStateCreateInfo vertex{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState both[2]{};
        both[0].colorWriteMask = both[1].colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 2, blend.pAttachments = both;
        const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount = 2, dynamic.pDynamicStates = states;
        const VkFormat formats[2] = {f.format, VK_FORMAT_R8G8B8A8_UNORM};
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 2, rendering.pColorAttachmentFormats = formats;
        VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering};
        gi.stageCount = 2, gi.pStages = stages, gi.pVertexInputState = &vertex, gi.pInputAssemblyState = &assembly;
        gi.pViewportState = &viewport, gi.pRasterizationState = &raster, gi.pMultisampleState = &multisample;
        gi.pColorBlendState = &blend, gi.pDynamicState = &dynamic, gi.layout = layout;
        VkPipeline pipeline;
        OK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gi, nullptr, &pipeline));

        uint64_t wrong = 0, blocks = 0;
        for (uint32_t turn = 0; turn < turns; turn++) {
            const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            OK(vkBeginCommandBuffer(cmd, &begin));
            barrier(cmd, turn ? VK_NULL_HANDLE : target.image), barrier(cmd, turn ? VK_NULL_HANDLE : read.image);
            for (uint32_t mode : {0u, 3u}) {   // (the picture; behind a full barrier, the triangles that read it and write another)
                VkRenderingAttachmentInfo at[2]{};
                for (int i = 0; i < 2; i++)
                    at[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, at[i].imageView = i ? read.attach : target.attach,
                    at[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL, at[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, at[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
                ri.renderArea = {{0, 0}, {size, size}}, ri.layerCount = 1, ri.colorAttachmentCount = 2, ri.pColorAttachments = at;
                vkCmdBeginRendering(cmd, &ri);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
                const VkViewport vp{0, 0, (float)size, (float)size, 0, 1};
                vkCmdSetViewport(cmd, 0, 1, &vp), vkCmdSetScissor(cmd, 0, 1, &ri.renderArea);
                const Push push{mode, turn, cells, size};
                vkCmdPushConstants(cmd, layout, range.stageFlags, 0, sizeof push, &push);
                vkCmdDraw(cmd, mode ? cells * cells * 6 : 3, 1, 0, 0);
                vkCmdEndRendering(cmd);
                barrier(cmd);
            }
            VkBufferImageCopy copy{};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, copy.imageExtent = {size, size, 1};
            vkCmdCopyImageToBuffer(cmd, read.image, VK_IMAGE_LAYOUT_GENERAL, back, 1, &copy);
            barrier(cmd);
            OK(vkEndCommandBuffer(cmd));
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            submit.commandBufferCount = 1, submit.pCommandBuffers = &cmd;
            OK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
            OK(vkQueueWaitIdle(queue));
            std::vector<uint8_t> hit((size_t)(size / 8) * (size / 8));
            for (uint32_t y = 0; y < size; y++) for (uint32_t x = 0; x < size; x++) {
                const uint8_t* p = pixels + ((size_t)y * size + x) * 4;
                bool bad = false;
                for (int k = 0; k < f.channels; k++) bad |= abs(p[k] - picture(x, y, turn, k)) > f.slack;
                if (bad) wrong++, hit[(size_t)(y / 8) * (size / 8) + x / 8] = 1;
            }
            for (const uint8_t h : hit) blocks += h;
        }
        printf("  %-9s %-22s %9llu wrong pixels in %7llu 8x8 blocks, %u turns of %ux%u\n", f.name, c.name, (unsigned long long)wrong,
               (unsigned long long)blocks, turns, size, size);
        fflush(stdout);
        (c.fixed ? wrong_fixed : c.ways.compress ? wrong_open : wrong_before) += wrong;
        vkDestroyPipeline(device, pipeline, nullptr), vkDestroyDescriptorPool(device, sets, nullptr);
        drop_image(target), drop_image(read);
    }
    printf(wrong_before ? "This GPU shows the fault with the renderer's images as they were before.\n"
           : wrong_open ? "This GPU shows the fault only once its images may be compressed (RX_VK_TARGET_COMPRESS=1).\n"
                        : "This GPU does not show the fault.\n");
    if (!fix.usage && !fix.control) return printf("The fix cannot be asked for here.\n"), 0;
    printf(wrong_fixed ? "FAIL: the fix leaves wrong pixels\n" : "The fix: no wrong pixel.\n");
    return wrong_fixed != 0;
}
