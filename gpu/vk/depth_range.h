// (TotK NS2E) NVN's clip space has its near plane at z = -w (nvnDeviceSetDepthMode), Vulkan's at 0. The vertex stage can halve the
// range, z = (z + w) / 2, or the viewport can take it as it is (VK_EXT_depth_clip_control, negativeOneToOne), as the console's does.
//
// The sum costs precision where TotK has none to spare. Its near plane is at 0.1 m, so at 1 km a step of the depth buffer is
// already about half a metre, and z + w is rounded to a step as large again, for each vertex and each camera anew.
#pragma once
#include <vulkan/vulkan_core.h>

namespace depth_range {

/// What a pipeline of the game's vertex stages chains to its viewport state. Must outlive the pipeline's creation
struct ClipControl {
    VkPipelineViewportDepthClipControlCreateInfoEXT info{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_DEPTH_CLIP_CONTROL_CREATE_INFO_EXT};
    ClipControl(bool native, bool minus_w) { info.negativeOneToOne = native && minus_w ? VK_TRUE : VK_FALSE; }
    const void* next() const { return info.negativeOneToOne ? &info : nullptr; }
};

}   // namespace depth_range
