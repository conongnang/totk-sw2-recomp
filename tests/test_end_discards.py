"""RX_VK_DISCARD_ENDS=1 (gpu/vk/end_discards.h, after TotK Recomp c8b88f7): a translated shader's discard ends the pixel
only where nothing after it needs the pixel's neighbours. No game, no GPU.

Small fragment shaders with `demote` are compiled by glslang and rewritten; each says how many of its discards must end.
Every changed module must be valid SPIR-V (spirv-val, where there is one). Each part of the rule taken out must fail a case.

python -I -B tests/test_end_discards.py [--cxx clang++] [--glslang glslangValidator] [--spirv-val spirv-val]
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--glslang", "{glslang}"]
ROOT = Path(__file__).resolve().parents[1]
HEAD = """#version 460
#extension GL_EXT_demote_to_helper_invocation : require
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_KHR_shader_subgroup_quad : require
layout(location=0) in vec4 a;
layout(location=1) flat in int n;
layout(location=0) out vec4 o;
layout(binding=0) uniform sampler2D t;
layout(binding=1) buffer B { uint u[]; };
"""
# (name, functions, main's body, discards, those that end)
CASES = [
    ("leaf", "", "vec4 c = texture(t, a.xy); if (c.a < 0.5) demote; o = c * a.z;", 1, 1),
    ("sample after", "", "if (a.w < 0.5) demote; o = texture(t, a.xy);", 1, 0),
    ("sample after, its level given", "", "if (a.w < 0.5) demote; o = textureLod(t, a.xy, 0.0) + textureGather(t, a.xy);", 1, 1),
    ("derivative after", "", "if (a.w < 0.5) demote; o = dFdx(a);", 1, 0),
    ("level query after", "", "if (a.w < 0.5) demote; o = vec4(textureQueryLod(t, a.xy), 0, 0);", 1, 0),
    ("quad after", "", "if (a.w < 0.5) demote; o = subgroupQuadSwapHorizontal(a);", 1, 0),
    ("ballot after", "", "if (a.w < 0.5) demote; o = vec4(subgroupBallot(a.x > 0.0));", 1, 0),
    ("write after", "", "if (a.w < 0.5) demote; atomicAdd(u[0], 1); o = a;", 1, 1),
    ("two, a sample between", "", "if (a.w < 0.5) demote; vec4 c = texture(t, a.xy); if (c.a < 0.5) demote; o = c;", 2, 1),
    ("sample in its own block", "", "demote; o = texture(t, a.xy);", 1, 0),
    ("two in one block", "", "demote; demote; o = a;", 2, 2),
    ("sample in the other branch", "", "if (a.w < 0.5) { demote; o = a; } else { o = texture(t, a.xy); }", 1, 1),
    ("value past the branch", "", "vec4 c; if (a.w < 0.5) { c = a * 2.0; demote; } else c = a; o = c;", 1, 1),
    ("loop comes back to a sample", "", "o = a; for (int i = 0; i < n; i++) { o += texture(t, o.xy); if (o.x > 9.0) demote; }", 1, 0),
    ("loop with none", "", "o = a; for (int i = 0; i < n; i++) { o += a; if (o.x > 9.0) demote; }", 1, 1),
    ("loop's continue part", "", "o = a; int i = 0; do { o += a; } while ((o.x > 9.0 ? (i += 2) : (i += 1)) < n); demote;", 1, 1),
    ("sample in a loop before", "", "o = a; for (int i = 0; i < n; i++) o += texture(t, o.xy); if (o.x > 9.0) demote;", 1, 1),
    ("switch", "", "o = a; switch (n) { case 1: demote; break; case 2: o = texture(t, a.xy); break; default: o *= 2.0; } o += a;", 1, 1),
    ("call that samples", "vec4 g() { return texture(t, a.yz); } vec4 f() { return g(); }", "if (a.w < 0.5) demote; o = f();", 1, 0),
    ("call that does not", "vec4 f(vec4 v) { return v * v; }", "if (a.w < 0.5) demote; o = f(a);", 1, 1),
    ("discard in a call", "void f() { if (a.w < 0.5) demote; }", "f(); o = a;", 1, 0),
    ("none", "", "o = texture(t, a.xy);", 0, 0),
]
# (a discard in a loop's continue part, which GLSL cannot say and a recompiled shader may hold: the loop has to reach its head
# again, so it stays. (operation, operands))
LOOP = [(17, 1), (17, 5379), (14, 0, 1), (15, 4, 1, 0x6E69616D, 0), (16, 1, 7), (19, 2), (33, 3, 2), (20, 4), (41, 4, 5),
        (54, 2, 1, 0, 3), (248, 10), (249, 11), (248, 11), (246, 13, 12, 0), (250, 5, 14, 13), (248, 14), (249, 12),
        (248, 12), (5380,), (249, 11), (248, 13), (253,), (56,)]


def loop_module():
    words = [0x07230203, 0x00010600, 0, 20, 0]
    for op in LOOP:
        words += [len(op) << 16 | op[0], *op[1:]]
    return struct.pack("<%dI" % len(words), *words)


# (the header's text, what a mutant has in its place)
MUTANTS = [
    ("later |= asking[c] != 0;", ";"),
    ("if (!asks(d, k.end)) ends", "ends"),
    ("for (const uint32_t t : body.blocks[it->second].to) open.push_back(t);", ""),
    ("fn.needs = more = true;", ""),
    ("going_on[c] = 1;", ";"),
    ("(op >= 207 && op <= 215) ||", ""),
    ("case 87: case 89:", "case 89:"),
    ("(op >= 333 && op <= 366) ||", ""),
]


def run(command, **more):
    return subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=120, **more)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    parser.add_argument("--glslang", default="glslangValidator")
    parser.add_argument("--spirv-val", default="spirv-val")
    args = parser.parse_args()
    header = (ROOT / "gpu/vk/end_discards.h").read_text(encoding="utf-8")
    try:
        validated = run([args.spirv_val, "--version"]).returncode == 0
    except OSError:
        validated = False
    with tempfile.TemporaryDirectory(prefix="end-discards-") as tmp:
        tmp = Path(tmp)
        for n, (name, functions, body, _, _) in enumerate(CASES):
            (tmp / ("%d.frag" % n)).write_text(HEAD + functions + "\nvoid main() { " + body + " }\n", encoding="utf-8")
            r = run([args.glslang, "--target-env", "vulkan1.3", "-o", tmp / ("%d.spv" % n), tmp / ("%d.frag" % n)])
            if r.returncode:
                raise SystemExit("%s did not compile:\n%s" % (name, r.stdout + r.stderr))
        cases = CASES + [("discard in a loop's continue part", "", "", 1, 0)]
        (tmp / ("%d.spv" % len(CASES))).write_bytes(loop_module())
        for m, mutant in enumerate([None] + MUTANTS):
            folder = tmp / ("m%d" % m)
            folder.mkdir()
            if mutant and mutant[0] not in header:
                raise SystemExit("FAIL: end_discards.h no longer holds %r: update this check" % mutant[0])
            (folder / "end_discards.h").write_text(header.replace(*mutant) if mutant else header, encoding="utf-8")
            r = run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", *([] if mutant else ["-Werror"]), "-I", folder,
                     ROOT / "tests/end_discards_test.cpp", "-o", folder / "fixture.exe"])
            if r.returncode:
                raise SystemExit("the fixture did not build:\n" + r.stdout + r.stderr)
            wrong = []
            for n, (name, _, _, discards, ended) in enumerate(cases):
                r = run([folder / "fixture.exe", tmp / ("%d.spv" % n), folder / "out.spv"])
                if r.returncode or r.stdout.split() != [str(discards), str(ended), str(int(ended > 0))]:
                    wrong.append("%s: %d discards, %d end; got %s%s" % (name, discards, ended, r.stdout.strip(), r.stderr))
                elif not mutant and validated:
                    v = run([args.spirv_val, "--target-env", "vulkan1.3", folder / "out.spv"])
                    if v.returncode:
                        wrong.append("%s: not valid any more: %s" % (name, v.stdout + v.stderr))
            if wrong and not mutant:
                raise SystemExit("FAIL\n" + "\n".join(wrong))
            if mutant and not wrong:
                raise SystemExit("FAIL: passes with %r taken out" % mutant[0])
    print("PASS: %d shaders' discards end only where nothing needs the pixel after%s" %
          (len(cases), "" if validated else " (no spirv-val: the changed modules were not validated)"))


if __name__ == "__main__":
    main()
