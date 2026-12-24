#version 450
// TotK's per-object motion (vk_totk_motion.cpp): a scene draw made again with the motion variant of its vertex shader
// (totk_motion_spirv.h). Where the draw is what the scene's depth shows, the motion from where it is now (the pixel, the jitter
// taken off) to where it was, in render pixels as shaders/dlss_prep.comp makes them.
//
// The test against the depth is TotK Recomp's (b20e0fa3), Copyright (c) 2026 Valiantsin Dzerakh, MIT (LICENSE-MIT): a surface an
// object faded in front of the camera or an alpha test left out is not the one the picture shows, and keeps the motion under it.
// Its margin is 1 % of the distance to the nearer end of the depth range: the variant's position is the game's sum compiled
// again, and need not come out the same to the last bit.
layout(binding = 64) uniform sampler2D scene_depth;
layout(push_constant) uniform P {
    vec2 size;     // (the scene's, in pixels)
    vec2 jitter;   // (this frame's, in clip space, y up)
} pc;
layout(location = 0) in vec4 before;
layout(location = 0) out vec2 motion;

void main() {
    const float scene = texelFetch(scene_depth, ivec2(gl_FragCoord.xy), 0).r;
    const float z = gl_FragCoord.z;
    if (abs(scene - z) > 0.01 * min(z, 1.0 - z) + 4e-7 || before.w <= 1e-6) discard;
    const vec2 now = vec2(gl_FragCoord.x / pc.size.x * 2.0 - 1.0, 1.0 - gl_FragCoord.y / pc.size.y * 2.0) - pc.jitter;
    const vec2 then = before.xy / before.w;
    const vec2 px = vec2(then.x - now.x, now.y - then.y) * 0.5 * pc.size;
    if (!all(lessThan(abs(px), vec2(16384.0)))) discard;
    motion = px;
}
