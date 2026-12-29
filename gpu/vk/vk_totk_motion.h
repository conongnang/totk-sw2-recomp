// TotK's per-object motion for the upscalers and the frame generation (vk_totk_motion.cpp): the scene's solid draws that move by
// themselves drawn again over the camera's motion. RX_VK_TOTK_OBJ_MOTION=0 turns it off
#pragma once

#include "vk_draw.h"
#include "vk_internal.h"
#include "vk_shader.h"
#include "vk_state.h"
#include "vk_texture.h"

namespace mkwvk {

/// The switch, in TotK: the draws are to be looked at. Read once
bool totk_motion_on();

/// A scene draw as draw() makes it. The caller has checked it is one of the solid scene's: whole viewport, one sample, depth
/// tested and written
struct TotkMotionDraw {
    const Texture* depth = nullptr;
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    bool restart = false;
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    VkFrontFace front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    float near_z = 0.0f, far_z = 1.0f;   // (the viewport's depth range)
    VkFormat attribute[16]{};            // (each as the game has it, vk_draw.h vertex_format_taken not asked yet; UNDEFINED: not set)
};
/// A draw into the scene's depth (indexed triangles, whole viewport), for the log line's counts: whether it tests and writes the
/// depth, without which it is not looked at
void totk_motion_seen(bool solid);
/// Whether draw() should describe this program's draws: its vertex shader has a motion variant (made on a worker at the first
/// ask) that reads more than the camera. null: no; else what totk_motion_note takes. inputs: the attributes the variant reads,
/// a bit each
void* totk_motion_wants(const Program& p, uint32_t* inputs);
void totk_motion_note(const NvnState& s, const Program& p, const DrawArgs& d, const TotkMotionDraw& m, void* wants);

/// This frame's noted draws that moved since the frame `last`, drawn into `motion` (RG16F, GENERAL, w x h, the camera's motion in
/// it), and the frame kept for the next. depth: the scene's, its view in layout; jitter: this frame's in clip space; history: the
/// engine has the frame before. The caller holds the temporal chain's lock. Returns the draws drawn
int totk_motion_draw(VkCommandBuffer cmd, const Texture* depth, VkImageView view, VkImageLayout layout, VkSampler point,
                     VkImageView motion, uint32_t w, uint32_t h, const float jitter[2], bool history, uint64_t last);
/// Its buffers let go, with the chain's (the chain's lock held)
void totk_motion_drop();

}   // namespace mkwvk
