// SPDX-License-Identifier: GPL-3.0-or-later
// (TotK NS2E) Which texture the half-size distance's second gather reads (eden/shader_recompiler/ir_opt/scene_distance_pass.h): the distance
// the scene's passes wrote beside the depth it names, or none. Inside vk_draw.cpp's namespace, after Targets.
#pragma once

/// (TotK NS2E) The scene's distance beside its depth (scene_distance_pass.h): the eighth colour target, R32F, of the passes that draw into
/// that depth (D32F). Noted when a pass's targets are resolved, taken as written when the pass begins
struct SceneDistance {
    Texture *depth = nullptr, *distance = nullptr;
    uint32_t depth_id = 0, distance_id = 0;
    uint64_t destroy_gen = 0, frame = ~0ull;
    nvn_tex t{};
    nvn_view v{};
    bool has_view = false;
};
thread_local SceneDistance scene_distance;
void scene_distance_note(const Targets& at, const NvnState& s) {
    if (at.n != 8 || !at.depth || at.depth_format != VK_FORMAT_D32_SFLOAT || !at.color[7] || at.color_format[7] != VK_FORMAT_R32_SFLOAT ||
        at.color[7]->width != at.depth->width || at.color[7]->height != at.depth->height || !s.rt.color[7])
        return;
    SceneDistance& d = scene_distance;
    const bool same = d.depth == at.depth && d.distance == at.color[7] && d.depth_id == at.depth->id && d.distance_id == at.color[7]->id;
    if (!same) d.frame = ~0ull;
    d.depth = at.depth, d.distance = at.color[7], d.depth_id = at.depth->id, d.distance_id = at.color[7]->id;
    d.destroy_gen = texture_destroy_generation();
    d.t = *s.rt.color[7], d.has_view = s.rt.has_cview[7];
    if (d.has_view) d.v = s.rt.cview[7];
}
void scene_distance_written(const Targets& at) {
    if (at.n == 8 && at.depth && at.depth == scene_distance.depth && at.color[7] == scene_distance.distance)
        scene_distance.frame = texture_frame_no();
}
/// The view of the distance written beside this depth in this frame or the one before, or none
VkImageView scene_distance_view(const Texture* depth, VkImageViewType want, Texture** tex_out) {
    SceneDistance& d = scene_distance;
    if (!depth || depth != d.depth || depth->id != d.depth_id || texture_frame_no() - d.frame > 1) return VK_NULL_HANDLE;
    const uint64_t now = texture_destroy_generation();
    if (now != d.destroy_gen) {
        if (!texture_still_resolved(d.distance_id, d.destroy_gen, now)) return VK_NULL_HANDLE;
        d.destroy_gen = now;
    }
    if (texture_touch(d.distance, true) != d.distance) return VK_NULL_HANDLE;
    const VkImageView view = texture_view(d.distance, &d.t, d.has_view ? &d.v : nullptr, want, ViewUse::Sample);
    if (view) *tex_out = d.distance;
    return view;
}
