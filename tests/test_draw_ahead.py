"""RX_VK_DRAW_AHEAD (gpu/vk/ahead_draw.h, ahead_core.h): the draw-ahead helper's packets, with no GPU or game data.

Cuts the packet logic from gpu/vk/ahead_draw.h and runs tests/draw_ahead_test.cpp over it: what is taught, what refuses a
packet, what the draw after a skipped one gets, the camera's jitter, what the check (RX_VK_DRAW_AHEAD=2) calls wrong, a storage
buffer's end, the ring and the helper's core.
Each broken variant below must be caught. From Longshot d44ed8e69's draw_ahead check.

Run with python -I -B tests/test_draw_ahead.py [--cxx clang++].
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between, block  # noqa: E402
from test_tex_desc_memo import VK_INTERNAL_STUB, VK_SHADER_STUB, VK_STATE_STUB, VK_TEXTURE_STUB  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

# (the variant, the piece it breaks, what it changes there, what the test says of it)
MUST_FAIL = (
    ("a texture taught against an older registration is kept", "ah_learn",
     (("if (texture_slot_version(slot) != l.ver) {", "if (false) {"), ("x && texture_slot_version(slot) == l.ver)", "x)")),
     "the old texture under the new registration"),
    ("the slot's version is not read again after the slot", "ah_learn",
     (("x && texture_slot_version(slot) == l.ver)", "x)"),), "the texture of a slot registered meanwhile"),
    ("a skipped packet's first uses are forgotten", "ah_effects",
     (("owed.insert(owed.end(), k.touch, k.touch + k.n_touch), c.owed += k.n_touch;", "c.owed += k.n_touch;"),),
     "a skipped packet's texture was not touched"),
    ("a change of the mods' hooks is not asked", "ah_usable", (("if (k.hooks != hooks_generation())", "if (false)"),),
     "a stale packet was taken: a mod's hooks"),
    ("the changes are pushed whatever was drawn before", "ah_bind_desc", (("desc_seq == k.desc_prev", "true"),),
     "changes were pushed against a packet that was not drawn"),
    # (TotK NS2E)
    ("a texture pack's images are not asked", "ah_types", ((" ^ texture_pack_generation() * 0x9E3779B97F4A7C15ull", ""),),
     "a stale packet was taken: a texture pack's images"),
    ("an upload put off is not asked", "ah_effects", (("return there && ", "return "),),
     "a stale packet was taken: a first use whose upload is put off"),
    ("the program is taken by a slot registered anew", "ah_program_stands", (("k.reg == registrations_generation() && ", ""),),
     "a program picked by a slot registered anew since"),
    ("the camera is bound without its jitter", "ah_bind_desc", (("u.cam && temporal_totk_camera_jitter(u.addr, clip)", "false"),),
     "the camera has the frame's jitter"),
    ("the camera's copy is pushed at every draw", "ah_bind_desc", (("rest &= ~(1ull << wi);", "(void)0;"),),
     "the camera's copy was pushed again for a draw it had not changed for"),
    ("a new copy of the camera is taken for the last", "ah_bind_desc", ((" && a.offset == b.offset", ""),), "a new copy of the camera is bound"),
    ("the check knows only the stream in use", "ah_check", (("size_t i = 0; b && i <= cur->si", "size_t i = cur->si; b && i <= cur->si"),),
     "a copy made before the recording's stream moved is right"),
    ("the check takes any stream its slot keeps", "ah_check", (("i <= cur->si && ", ""),), "a stream the recording did not reach was let through"),
    ("the check takes a copy with nothing to copy for", "ah_check", (("(in && updated(w))", "in"),), "a copy with no update under it was let through"),
    ("the check leaves a bank in the stream before out", "ah_check", (("kind == kBank && in)", "kind == kBank && in && b.buffer == cur->stream)"),),
     "a wrong bank in the stream before was let through"),
    ("a storage buffer goes past its pool", "ah_storage", (("size = storage_range::in_pool(size, end - addr)", "(void)0"),),
     "a storage buffer ends with its pool"),
    ("the helper is given an efficiency core", "ahead_core", (("cores[i].cls != fast || ", ""),), "an E-core lies below the kept one"),
    ("the helper is given the render thread's other hyperthread", "ahead_core", (("(m & (kept | taken))", "m == kept || m == taken"),),
     "never a hyperthread of the render thread's core"),
    ("a PC of 4 cores has it on by itself", "ahead_core", (("cores >= 6 ? 1 : 0", "cores >= 4 ? 1 : 0"),), "off by itself on 4 cores"),
    ("no PC has it on by itself", "ahead_core", (("cores >= 6 ? 1 : 0", "cores > 99 ? 1 : 0"),), "on by itself from 6 cores"),
)


def pieces():
    ahead = (ROOT / "gpu/vk/ahead_draw.h").read_text(encoding="utf-8")
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    return {
        "ah_types": between(ahead, "constexpr uint32_t kRing = 512", "static std::unique_ptr<Recipe> recipe_make("),
        "ah_learn": between(ahead, "static uint64_t hash_words(", "static bool bank_info("),
        "ah_effects": between(ahead, "static void teach(const Learn& l) {", "static void targets_seen("),
        "ah_program_stands": block(ahead, "static bool program_stands("),
        "ah_usable": block(ahead, "static bool usable("),
        "ah_bind_desc": block(ahead, "static void bind_desc("),
        "ah_check": between(ahead, "static void check(const Pkt& k,", "static void check_vb("),
        "stream": "\n".join(block(draw, m) for m in ("bool stream_insert(", "bool stream_next(", "bool stream_reserve(", "uint64_t stream_alloc(")),
        "ah_storage": block(ahead, "for (uint32_t i = 0; i < o.count; i++) {\n                uint64_t addr, size;"),
        "ah_ring": "\n".join(block(ahead, m) for m in ("bool ahead_room() {", "void ahead_reset(int level) {",
                                                       "void ahead_finish() {", "void ahead_take(const uint8_t* op) {")),
        "ahead_core": (ROOT / "gpu/vk/ahead_core.h").read_text(encoding="utf-8"),
    }


def build_and_run(cxx, tmp, cut):
    inc = tmp / "inc"
    (inc / "cut").mkdir(parents=True, exist_ok=True)
    state = VK_STATE_STUB.replace("    uint32_t cs_push_n = 0;\n", "    uint32_t cs_push_n = 0;\n    uint64_t bind_gen = 0;\n")
    assert "bind_gen" in state
    for name, text in (("vk_state.h", state), ("vk_internal.h", VK_INTERNAL_STUB), ("vk_shader.h", VK_SHADER_STUB),
                       ("vk_texture.h", VK_TEXTURE_STUB)):
        (inc / name).write_text(text, encoding="utf-8")
    for name in ("tex_desc_memo.h", "storage_range.h"):
        shutil.copyfile(ROOT / "gpu/vk" / name, inc / name)
    for name, text in cut.items():
        (inc / "ahead_core.h" if name == "ahead_core" else inc / "cut" / (name + ".inc")).write_text(text, encoding="utf-8")
    exe = tmp / "draw_ahead.exe"
    subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers", "-Wno-unused-function",
                    "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-unknown-warning-option", "-Wno-unused-but-set-global",
                    "-Wno-class-memaccess", "-I", str(inc), str(ROOT / "tests/draw_ahead_test.cpp"), "-o", str(exe)], check=True)
    done = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    return done.returncode, done.stdout + done.stderr


def source_checks():
    """The draw and its packet end a storage buffer by the same rule, and only plain draws have a packet"""
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    ahead = (ROOT / "gpu/vk/ahead_draw.h").read_text(encoding="utf-8")
    for text in ('env_on_or("RX_VK_SSBO_POOL_END", 1)', "size >= storage_range::kAsk", "storage_range::in_pool(size, end - addr)"):
        if text not in draw or text not in ahead:
            raise SystemExit("FAIL: the draw and the packet do not both have " + text)
    if "ah::Pkt* ahk = d.mesh || d.indirect ? nullptr : ah::now;" not in draw:
        raise SystemExit("FAIL: draw() does not leave a mesh or an indirect draw to itself")
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    if 'const char* const e = getenv("RX_VK_DRAW_AHEAD");\n        return e && *e ? atoi(e) : ahead_core::by_default(usable_cores());' not in replay:
        raise SystemExit("FAIL: RX_VK_DRAW_AHEAD is not by the PC's cores when it is unset")
    if "const AheadHold ahead_hold;" not in block(replay, "void split_part(VkCommandBuffer& cmd) {"):
        raise SystemExit("FAIL: a part ends with the helper inside a draw")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    source_checks()
    cut = pieces()
    with tempfile.TemporaryDirectory(prefix="draw-ahead-") as folder:
        rc, out = build_and_run(args.cxx, Path(folder), cut)
        print(out, end="")
        if rc:
            raise SystemExit("FAIL: the packets of ahead_draw.h")
        for name, piece, changes, says in MUST_FAIL:
            text = cut[piece]
            for old, new in changes:
                if text.count(old) != 1:
                    raise SystemExit("FAIL: the variant '%s' finds %d of %r" % (name, text.count(old), old))
                text = text.replace(old, new)
            rc, out = build_and_run(args.cxx, Path(folder), {**cut, piece: text})
            if not rc or says not in out:
                raise SystemExit("FAIL: the broken variant '%s' was not caught as '%s': %s" % (name, says, out))
            print("caught: " + name)
    print("PASS: the draw-ahead packets, and %d broken variants caught" % len(MUST_FAIL))


if __name__ == "__main__":
    main()
