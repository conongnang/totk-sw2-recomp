#version 450
// self_read_probe.cpp: a triangle over the whole target, or (mode bit 0) a grid of small triangles that covers it once, its lines
// skewed so that they cross the 8x8 blocks
layout(push_constant) uniform P { uint mode, turn, cells, size; } pc;
void main() {
    if ((pc.mode & 1u) == 0u) {
        gl_Position = vec4(vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2 - 1, 0.5, 1);
        return;
    }
    const vec2 corner[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(0, 1), vec2(1, 0), vec2(1, 1));
    const uint cell = uint(gl_VertexIndex) / 6u;
    const vec2 g = vec2(cell % pc.cells, cell / pc.cells) + corner[uint(gl_VertexIndex) % 6u];
    vec2 p = g / float(pc.cells) * 2 - 1;
    if (g.x > 0 && g.y > 0 && g.x < pc.cells && g.y < pc.cells) p += vec2(sin(g.y * 1.7), cos(g.x * 2.3)) * 0.35 / float(pc.cells);
    gl_Position = vec4(p, 0.5, 1);
}
