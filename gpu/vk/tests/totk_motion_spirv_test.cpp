// The motion variant of a vertex shader (gpu/vk/totk_motion_spirv.h), run: small modules of the shape the SM86 translator writes
// are made here (nothing of the game's), made into their variants, and the variants run by a small interpreter. The position
// must be this frame's and the location 0 output the same sum over the frame before's moving blocks. tests/test_totk_motion_spirv.py
#include "../totk_motion_spirv.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace {
using Words = std::vector<uint32_t>;
using Vec = std::vector<float>;
void need(bool ok, const char* why) {
    if (!ok) std::fprintf(stderr, "FAIL: %s\n", why), std::exit(1);
}

struct Module {
    Words w{0x07230203, 0x00010600, 0, 200, 0};
    void op(uint32_t code, std::initializer_list<uint32_t> a) {
        w.push_back(uint32_t(a.size() + 1) << 16 | code);
        w.insert(w.end(), a);
    }
    void op_text(uint32_t code, std::initializer_list<uint32_t> a, const char* s, std::initializer_list<uint32_t> after = {}) {
        Words t(std::strlen(s) / 4 + 1, 0);
        std::memcpy(t.data(), s, std::strlen(s));
        w.push_back(uint32_t(a.size() + t.size() + after.size() + 1) << 16 | code);
        w.insert(w.end(), a);
        w.insert(w.end(), t.begin(), t.end());
        w.insert(w.end(), after);
    }
};

// ids
enum : uint32_t {
    MAIN = 1, VOID, FN, F32, V4, U32, BOOL, ARR, BLOCK, P_UNI, P_UNI_V4, P_IN, P_OUT, P_PRIV, P_OUT_F, U0, U2, F0, FHALF, U8, V0,
    C4 = 30, C7, C11, IN, POS, COLOUR, REG, SSBO, P_SSBO, P_SSBO_V4, C9,
    L0 = 60, L1, L2, L3, A, B, C, D, E, F, G, H, I, J, K, M, N, O, P, Q, R, S, T, X, Y, Z,
};
enum class Kind { Plain, SsboRead, NoNames, TwoFunctions, NoCamera };

/// position = (in + c7[0]) * c11[0], negated's place taken by c7[0] where in.x < 0, plus c4[0]; then z = (z + w) / 2, as the
/// translator writes it. colour = c9[0] and a storage buffer write: neither may be in the variant
Words shader(Kind kind) {
    Module m;
    m.op(17, {1});
    m.op(14, {0, 1});
    m.op_text(15, {0, MAIN}, "main", {IN, POS, COLOUR, REG, C4, C7, C11, C9, SSBO});
    const char* names[4] = {"c4", "c7", "c11", "c9"};
    const uint32_t vars[4] = {C4, C7, C11, C9};
    for (uint32_t i = 0; i < 4; i++) {
        if (kind != Kind::NoNames) m.op_text(5, {vars[i]}, kind == Kind::NoCamera && !i ? "c3" : names[i]);
        m.op(71, {vars[i], 33, 5 + i});
        m.op(71, {vars[i], 34, 0});
    }
    m.op(71, {SSBO, 33, 9}), m.op(71, {SSBO, 34, 0});
    m.op(71, {IN, 30, 2}), m.op(71, {POS, 11, 0}), m.op(71, {COLOUR, 30, 0});
    m.op(71, {C, 42}), m.op(71, {ARR, 6, 16}), m.op(71, {BLOCK, 2}), m.op(72, {BLOCK, 0, 35, 0});
    m.op(19, {VOID}), m.op(33, {FN, VOID}), m.op(22, {F32, 32}), m.op(23, {V4, F32, 4}), m.op(21, {U32, 32, 0}), m.op(20, {BOOL});
    m.op(43, {U32, U0, 0}), m.op(43, {U32, U2, 2}), m.op(43, {U32, U8, 8}), m.op(43, {F32, F0, 0}), m.op(43, {F32, FHALF, 0x3f000000});
    m.op(44, {V4, V0, F0, F0, F0, F0});
    m.op(28, {ARR, V4, U8}), m.op(30, {BLOCK, ARR});
    m.op(32, {P_UNI, 2, BLOCK}), m.op(32, {P_UNI_V4, 2, V4}), m.op(32, {P_IN, 1, V4}), m.op(32, {P_OUT, 3, V4}), m.op(32, {P_PRIV, 6, V4});
    m.op(32, {P_OUT_F, 3, F32}), m.op(32, {P_SSBO, 12, BLOCK}), m.op(32, {P_SSBO_V4, 12, V4});
    for (const uint32_t v : vars) m.op(59, {P_UNI, v, 2});
    m.op(59, {P_IN, IN, 1}), m.op(59, {P_OUT, POS, 3}), m.op(59, {P_OUT, COLOUR, 3}), m.op(59, {P_PRIV, REG, 6}), m.op(59, {P_SSBO, SSBO, 12});
    m.op(54, {VOID, MAIN, 0, FN}), m.op(248, {L0});
    m.op(65, {P_UNI_V4, A, C7, U0, U0}), m.op(61, {V4, B, A});
    m.op(61, {V4, D, IN}), m.op(129, {V4, C, D, B}), m.op(62, {REG, C});
    m.op(65, {P_UNI_V4, S, C9, U0, U0}), m.op(61, {V4, T, S}), m.op(62, {COLOUR, T});
    m.op(65, {P_SSBO_V4, X, SSBO, U0, U0});
    if (kind == Kind::SsboRead) m.op(61, {V4, Y, X}), m.op(62, {REG, Y});
    m.op(62, {X, T});
    m.op(81, {F32, E, D, 0}), m.op(184, {BOOL, F, E, F0}), m.op(247, {L2, 0}), m.op(250, {F, L1, L2});
    m.op(248, {L1}), m.op(62, {REG, B}), m.op(249, {L2}), m.op(248, {L2});
    m.op(61, {V4, G, REG}), m.op(65, {P_UNI_V4, H, C11, U0, U0}), m.op(61, {V4, I, H}), m.op(133, {V4, J, G, I});
    m.op(65, {P_UNI_V4, K, C4, U0, U0}), m.op(61, {V4, M, K}), m.op(129, {V4, N, J, M}), m.op(62, {POS, N});
    m.op(65, {P_OUT_F, O, POS, U2}), m.op(61, {V4, P, POS}), m.op(81, {F32, Q, P, 2}), m.op(81, {F32, R, P, 3});
    m.op(129, {F32, Z, Q, R}), m.op(133, {F32, L3, Z, FHALF}), m.op(62, {O, L3});
    m.op(253, {}), m.op(56, {});
    if (kind == Kind::TwoFunctions) m.op(54, {VOID, 190, 0, FN}), m.op(248, {191}), m.op(253, {}), m.op(56, {});
    return m.w;
}

/// Runs a module's entry point: uniform variables by their binding, the input at location 2; the outputs by "position" and
/// their location. Knows the instructions the modules above have, and ends the test at any other
struct Run {
    std::map<uint32_t, Vec> uniforms;   // binding -> c[0]
    Vec input;
    std::map<int, Vec> outputs;   // -1 the position
    void go(const Words& w) {
        struct Pointer { uint32_t var; int element; };
        std::map<uint32_t, Vec> value, memory;
        std::map<uint32_t, Pointer> pointer;
        std::map<uint32_t, uint32_t> binding, location, storage, constant;
        std::map<uint32_t, size_t> function, label;
        uint32_t entry = 0, position = 0;
        for (size_t at = 5; at < w.size(); at += w[at] >> 16) {
            const uint32_t* i = &w[at];
            switch (i[0] & 0xffff) {
            case 15: entry = i[2]; break;
            case 54: need(function.emplace(i[2], at).second, "an id made twice"); break;
            case 248: need(label.emplace(i[1], at).second, "a label made twice"); break;
            case 71:
                if (i[2] == 33) binding[i[1]] = i[3];
                if (i[2] == 30) location[i[1]] = i[3];
                if (i[2] == 11) position = i[1];
                break;
            case 43: constant[i[2]] = i[3], value[i[2]] = Vec{0}, std::memcpy(value[i[2]].data(), &i[3], 4); break;
            case 59:
                storage[i[2]] = i[3], pointer[i[2]] = {i[2], -1}, memory[i[2]] = Vec(4, 0.0f);
                if (i[3] == 2) need(uniforms.count(binding[i[2]]), "a uniform block on no known binding"), memory[i[2]] = uniforms[binding[i[2]]];
                if (i[3] == 1) need(location[i[2]] == 2, "the input's location"), memory[i[2]] = input;
                need(i[3] != 12, "a storage buffer in the variant");
                break;
            }
        }
        std::vector<size_t> back;
        need(function.count(entry), "no entry point");
        for (size_t at = function[entry];;) {
            const uint32_t* i = &w[at];
            size_t next = at + (i[0] >> 16);
            const auto V = [&](uint32_t id) -> Vec& { need(value.count(id), "a value not made yet"); return value[id]; };
            const auto each = [&](auto f) { Vec a = V(i[3]), b = V(i[4]); for (size_t k = 0; k < a.size(); k++) a[k] = f(a[k], b[k]); value[i[2]] = a; };
            switch (i[0] & 0xffff) {
            case 54: case 248: case 247: break;
            case 57: back.push_back(next), next = function.at(i[3]); break;
            case 61: {
                const Pointer p = pointer.at(i[3]);
                value[i[2]] = p.element < 0 ? memory[p.var] : Vec{memory[p.var][(size_t)p.element]};
                break;
            }
            case 62: {
                const Pointer p = pointer.at(i[1]);
                need(storage[p.var] != 2, "a store to a uniform block");
                if (p.element < 0) memory[p.var] = V(i[2]);
                else memory[p.var][(size_t)p.element] = V(i[2])[0];
                break;
            }
            case 65:   // (into a block: its vector 0; into an output: a component)
                pointer[i[2]] = storage[i[3]] == 2 ? Pointer{i[3], -1} : Pointer{i[3], (int)constant.at(i[4])};
                break;
            case 81: value[i[2]] = Vec{V(i[3])[i[4]]}; break;
            case 129: each([](float a, float b) { return a + b; }); break;
            case 133: each([](float a, float b) { return a * b; }); break;
            case 184: each([](float a, float b) { return a < b ? 1.0f : 0.0f; }); break;
            case 249: next = label.at(i[1]); break;
            case 250: next = label.at(V(i[1])[0] != 0.0f ? i[2] : i[3]); break;
            case 253:
                if (back.empty()) {
                    for (const auto& [id, c] : storage)
                        if (c == 3) outputs[id == position ? -1 : (int)location.at(id)] = memory[id];
                    return;
                }
                next = back.back(), back.pop_back();
                break;
            default: need(false, "an instruction the interpreter does not know");
            }
            at = next;
        }
    }
};

Vec expect(const Vec& in, const Vec& c4, const Vec& c7, const Vec& c11) {
    Vec r(4);
    for (size_t k = 0; k < 4; k++) r[k] = (in[0] < 0 ? c7[k] : in[k] + c7[k]) * c11[k] + c4[k];
    r[2] = (r[2] + r[3]) * 0.5f;
    return r;
}
}   // namespace

int main() {
    const totk_motion::Variant v = totk_motion::make_variant(shader(Kind::Plain));
    need(!v.spirv.empty(), v.why);
    need(v.banks == (1u << 4 | 1u << 7 | 1u << 11), "the banks the position reads (c9 is the colour's alone)");
    need(v.inputs == 1u << 2, "the attributes the position reads");
    const Vec c4{100, 200, 300, 400}, c7{1, 2, 3, 4}, c11{2, 2, 4, 1}, c4_then{110, 190, 330, 444}, c7_then{5, 7, 9, 11};
    for (const Vec& in : {Vec{1, 2, 3, 1}, Vec{-1, 2, 3, 1}}) {
        Run r;
        r.uniforms = {{4, c4}, {7, c7}, {11, c11}, {32 + 4, c4_then}, {32 + 7, c7_then}};
        r.input = in;
        r.go(v.spirv);
        need(r.outputs.size() == 2, "the variant's outputs are the position and location 0");
        need(r.outputs[-1] == expect(in, c4, c7, c11), "the position is not this frame's");
        need(r.outputs[0] == expect(in, c4_then, c7_then, c11), "the location 0 output is not the position from the frame before's moving blocks and this frame's others");
    }
    const struct { Kind kind; const char* why; } refused[] = {
        {Kind::SsboRead, "a storage buffer or a push constant"}, {Kind::NoNames, "a uniform block that is not a bank"},
        {Kind::TwoFunctions, "more than one function"}, {Kind::NoCamera, "no camera"}};
    for (const auto& c : refused) {
        const totk_motion::Variant r = totk_motion::make_variant(shader(c.kind));
        need(r.spirv.empty(), "a variant of a shader that can have none");
        if (std::strcmp(r.why, c.why)) std::fprintf(stderr, "FAIL: refused for \"%s\", not \"%s\"\n", r.why, c.why), std::exit(1);
    }
    Words cut = shader(Kind::Plain);
    for (size_t n = 0; n < cut.size(); n++) totk_motion::make_variant(Words(cut.begin(), cut.begin() + (ptrdiff_t)n));   // (no read past the end)
    std::puts("all checks passed");
}
