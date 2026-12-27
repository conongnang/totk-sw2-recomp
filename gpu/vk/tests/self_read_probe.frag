#version 450
// self_read_probe.cpp: writes a smooth picture, or (mode bit 1) reads its own pixel of the target it writes, keeps what it read
// in the second target and writes another picture
layout(push_constant) uniform P { uint mode, turn, cells, size; } pc;
layout(set = 0, binding = 0) uniform sampler2D self_tex;
layout(location = 0) out vec4 target;
layout(location = 1) out vec4 was_read;
vec4 picture(uvec2 p, uint turn) {   // (smooth, so that it compresses; self_read_probe.cpp picture() is the same)
    const uint a = (p.x / 16u + turn * 7u) & 63u, b = (p.y / 16u + turn * 13u) & 63u;
    return vec4(float(40u + a + (p.x & 1u)), float(60u + b), float(90u + ((a + b) & 31u) + (p.y & 1u)), 255.0) / 255.0;
}
void main() {
    const uvec2 p = uvec2(gl_FragCoord.xy);
    if ((pc.mode & 2u) == 0u) { target = was_read = picture(p, pc.turn); return; }
    const vec4 c = texelFetch(self_tex, ivec2(p), 0);
    float work = 0;   // (some work, as a material has, so that the draw's triangles overlap in time)
    for (int i = 0; i < 24; i++) work += textureLod(self_tex, (vec2(p) + 0.5) / float(pc.size), 0).r * 1e-9;
    was_read = c + work * 1e-9;
    target = picture(p.yx, pc.turn + 5u);
}
