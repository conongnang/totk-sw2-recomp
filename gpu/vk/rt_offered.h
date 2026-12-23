// Whether the Graphics tab offers the Ray tracing rows (LS_CAP_RAY_TRACING, settings/caps.cpp): the device traces (the scene part
// enabled acceleration structures and ray queries, vk_rt.h scene_supported), and, from NVIDIA, it is an RTX card. NVIDIA's
// driver lists ray queries on its cards with no ray tracing cores too (the GTX 10 and 16 series, TITAN Xp and TITAN V, Quadro
// P and T, "NVIDIA T1000") and runs them in software: the rows would cost many times what they cost on an RTX card. Every
// NVIDIA card with the cores says RTX in its name ("NVIDIA GeForce RTX 3090", "Quadro RTX 5000", "NVIDIA RTX A4000",
// "NVIDIA RTX 6000 Ada Generation"), so a name without it is not offered the rows: a name the rule does not know is left
// out rather than offered at software speed. Pure:
// tests/test_rt_offered.py. RX_VK_RT still turns the parts on there (vk_rt.h mode).
// And only in the game the parts are written for (rt_game_known): in another the device is not made with ray tracing at all
// (vk_rt_scene.cpp scene_device_extensions), so it does not trace and the rows are not offered.
#pragma once

#include <cstdint>
#include <cstring>

namespace mkwvk {

inline bool rt_rows_offered(bool traces, uint32_t vendor, const char* device_name) {
    if (!traces) return false;
    constexpr uint32_t kNvidia = 0x10de;
    return vendor != kNvidia || !device_name || std::strstr(device_name, "RTX");
}

/// Whether the ray-traced parts know this game's frame, by its main build id (MkwVkHost.game_build, lowercase hex; null or
/// empty: not known, the setup's preparation, which then makes the device as TotK's play does). They are written for Ocarina of
/// Time alone: the scene's camera is the vertex stage's uniform binding 0, the light goes into the forward renderer's light mask
/// and lit programs. TotK's camera is binding 1 (totk_taa.h) and its renderer is deferred: the parts never find its scene, and
/// a row switched on changed nothing in the picture
inline bool rt_game_known(const char* build_id) {
    return build_id && !std::strcmp(build_id, "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348");
}

}   // namespace mkwvk
