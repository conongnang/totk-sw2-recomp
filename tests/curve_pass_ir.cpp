// SPDX-License-Identifier: GPL-3.0-or-later
// The curve pass (ir_opt/curve_pass.h, the mods' CURVE program hooks) on synthetic programs of a tone map fit's shape (the
// scene times a constant buffer exposure, a fit whose FMA the spec names, a luminance whose weights tell the channels apart,
// target 0 under a peak of the same bank), its channels' fits emitted out of order. The fit here is ACES's Narkowicz fit,
// as a mod would bring it; the curve is this file's own, using every operation. The pass's IR is interpreted here and
// compared with the curve run on floats; the shapes it must not take are left as they are. tests/test_curve_pass.py builds
// and runs it.
#include <cmath>
#include <cstring>
#include <vector>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>
#include "shader_recompiler/frontend/ir/ir_emitter.h"
#include "shader_recompiler/frontend/ir/program.h"
#include "shader_recompiler/object_pool.h"
#include "shader_recompiler/ir_opt/curve_pass.h"

using namespace Shader;
namespace O = Shader::Optimization;

// (a curve of the test's own, every operation once at least: values 0 to 4 the scene's channels, the exposure, the peak)
const uint32_t kOps[][4] = {
    {O::kCurveImm, 0x3f000000u, 0, 0},  // 5: 0.5
    {O::kCurveMul, 0, 3, 0},            // 6: r * exposure
    {O::kCurveFma, 1, 3, 5},            // 7: g * exposure + 0.5
    {O::kCurveDiv, 2, 4, 0},            // 8: b / peak
    {O::kCurveNeg, 8, 0, 0},            // 9
    {O::kCurveAbs, 9, 0, 0},            // 10
    {O::kCurveSqrt, 10, 0, 0},          // 11
    {O::kCurveAdd, 6, 5, 0},            // 12
    {O::kCurveLog2, 12, 0, 0},          // 13
    {O::kCurveExp2, 11, 0, 0},          // 14
    {O::kCurveSub, 14, 5, 0},           // 15
    {O::kCurveGt, 6, 5, 0},             // 16: r * exposure > 0.5
    {O::kCurveLt, 7, 4, 0},             // 17
    {O::kCurveEq, 2, 2, 0},             // 18: true
    {O::kCurveAnd, 16, 18, 0},          // 19
    {O::kCurveSelect, 19, 13, 6},       // 20
    {O::kCurveSelect, 17, 7, 4},        // 21
    {O::kCurveMin, 20, 4, 0},           // 22: red
    {O::kCurveMax, 21, 5, 0},           // 23: green
    {O::kCurveMin, 15, 4, 0},           // 24: blue
};
constexpr uint32_t kOpCount = sizeof kOps / sizeof *kOps;

O::CurveSpec spec(float fit_a = 2.51f, float fit_b = 0.03f) {
    O::CurveSpec c;
    c.fit_a = fit_a, c.fit_b = fit_b;
    c.weights[0] = 0.29890000820159912109375f, c.weights[1] = 0.586600005626678466796875f;
    c.weights[2] = 0.1143999993801116943359375f;
    c.ops = &kOps[0][0], c.count = kOpCount;
    return c;
}

/// The curve on floats, as the pass emits it (a / b as a * (1 / b), a - b as a + -b)
std::array<float, 3> run_curve(std::array<float, 3> scene, float gain, float peak) {
    std::vector<float> v{scene[0], scene[1], scene[2], gain, peak};
    for (const auto& o : kOps) {
        const auto f = [&](uint32_t i) { return v[i]; };
        float r = 0;
        switch (o[0]) {
        case O::kCurveImm: std::memcpy(&r, &o[1], 4); break;
        case O::kCurveAdd: r = f(o[1]) + f(o[2]); break;
        case O::kCurveSub: r = f(o[1]) + -f(o[2]); break;
        case O::kCurveMul: r = f(o[1]) * f(o[2]); break;
        case O::kCurveFma: r = std::fma(f(o[1]), f(o[2]), f(o[3])); break;
        case O::kCurveDiv: r = f(o[1]) * (1.0f / f(o[2])); break;
        case O::kCurveNeg: r = -f(o[1]); break;
        case O::kCurveAbs: r = std::fabs(f(o[1])); break;
        case O::kCurveMin: r = std::fmin(f(o[1]), f(o[2])); break;
        case O::kCurveMax: r = std::fmax(f(o[1]), f(o[2])); break;
        case O::kCurveSqrt: r = std::sqrt(f(o[1])); break;
        case O::kCurveLog2: r = std::log2(f(o[1])); break;
        case O::kCurveExp2: r = std::exp2(f(o[1])); break;
        case O::kCurveSelect: r = f(o[1]) != 0.0f ? f(o[2]) : f(o[3]); break;
        case O::kCurveGt: r = f(o[1]) > f(o[2]); break;
        case O::kCurveLt: r = f(o[1]) < f(o[2]); break;
        case O::kCurveEq: r = f(o[1]) == f(o[2]); break;
        case O::kCurveAnd: r = f(o[1]) != 0.0f && f(o[2]) != 0.0f; break;
        }
        v.push_back(r);
    }
    const size_t n = v.size();
    return {v[n - 3], v[n - 2], v[n - 1]};
}

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)

constexpr u32 kBank = 3, kGain = 0x38, kPeak = 0x40;

enum class Shape { Game, NoLuminance, TwoExposures, GainFirst, RedFirst, Adapted, AdaptedFirst,
                   AdaptedRedFirst, DifferentAdaptation, MixedAdaptation, NonExposureScale, AdaptedTwoExposures };

struct Built {
    ObjectPool<IR::Inst> insts{256};
    ObjectPool<IR::Block> blocks{4};
    IR::Program program;
    std::array<IR::Inst*, 3> writes{};
};

void build(Built& b, Shape shape) {
    IR::Block* block = b.blocks.Create(b.insts);
    b.program.blocks.push_back(block);
    b.program.post_order_blocks.push_back(block);
    b.program.stage = Stage::Fragment;
    IR::IREmitter ir{*block};
    const IR::F32 gain = ir.GetFloatCbuf(ir.Imm32(kBank), ir.Imm32(kGain));
    const IR::F32 other_gain = ir.GetFloatCbuf(ir.Imm32(kBank), ir.Imm32(kGain + 4));
    const bool red_first = shape == Shape::RedFirst || shape == Shape::AdaptedRedFirst;
    const bool adapted = shape == Shape::Adapted || shape == Shape::AdaptedFirst || shape == Shape::AdaptedRedFirst ||
                         shape == Shape::DifferentAdaptation || shape == Shape::MixedAdaptation ||
                         shape == Shape::NonExposureScale || shape == Shape::AdaptedTwoExposures;
    const IR::F32 scale = shape == Shape::NonExposureScale ? IR::F32{ir.FPMax(other_gain, ir.Imm32(0.5f))}
                                                          : ir.FPExp2(ir.FPMin(other_gain, ir.Imm32(1.0f)));
    const IR::F32 other_scale = ir.FPExp2(ir.FPMin(IR::F32{ir.FPNeg(other_gain)}, ir.Imm32(1.0f)));
    std::array<IR::F32, 3> fitted;
    // (RedFirst: red's colour written before blue's and green's fits are made, then theirs after the luminance)
    const IR::F32 early_peak = red_first ? ir.GetFloatCbuf(ir.Imm32(kBank), ir.Imm32(kPeak)) : IR::F32{};
    for (const int c : red_first ? std::array<int, 3>{0, 2, 1} : std::array<int, 3>{2, 0, 1}) {
        // (the fits out of the channels' order: the luminance names them)
        const IR::F32 scene = ir.GetAttribute(IR::Attribute(int(IR::Attribute::Generic0X) + c));
        const IR::F32 g = (shape == Shape::TwoExposures || shape == Shape::AdaptedTwoExposures) && c == 1 ? other_gain : gain;
        const IR::F32 base = shape == Shape::GainFirst || shape == Shape::AdaptedFirst
                                 ? IR::F32{ir.FPMul(g, scene)} : IR::F32{ir.FPMul(scene, g)};
        const IR::F32 factor = shape == Shape::DifferentAdaptation && c == 1 ? other_scale : scale;
        const bool scaled = adapted && (shape != Shape::MixedAdaptation || c == 1);
        const IR::F32 x = !scaled ? base : shape == Shape::AdaptedFirst ? IR::F32{ir.FPMul(factor, base)}
                                                                 : IR::F32{ir.FPMul(base, factor)};
        const IR::F32 num = ir.FPMul(x, ir.FPFma(x, ir.Imm32(2.51f), ir.Imm32(0.03f)));
        const IR::F32 den = ir.FPFma(x, ir.FPFma(x, ir.Imm32(2.43f), ir.Imm32(0.59f)), ir.Imm32(0.14f));
        fitted[c] = ir.FPSaturate(ir.FPMul(num, IR::F32{ir.FPRecip(den)}));
        if (red_first && c == 0) ir.SetFragColor(0, 0, ir.FPMin(ir.FPMax(ir.Imm32(0.0f), fitted[0]), early_peak));
    }
    IR::F32 luminance = ir.Imm32(0.0f);
    if (shape != Shape::NoLuminance)
        luminance = ir.FPFma(fitted[2], ir.Imm32(0.1143999993801116943359375f),
                             ir.FPFma(fitted[0], ir.Imm32(0.29890000820159912109375f),
                                      ir.FPMul(fitted[1], ir.Imm32(0.586600005626678466796875f))));
    const IR::F32 peak = ir.GetFloatCbuf(ir.Imm32(kBank), ir.Imm32(kPeak));
    for (u32 c = red_first ? 1 : 0; c < 3; c++) {
        const IR::F32 expanded = ir.FPFma(luminance, ir.Imm32(0.25f), fitted[c]);
        ir.SetFragColor(0, c, ir.FPMin(ir.FPMax(ir.Imm32(0.0f), expanded), peak));
    }
    ir.SetFragColor(0, 3, ir.Imm32(1.0f));
    for (IR::Inst& inst : block->Instructions())
        if (inst.GetOpcode() == IR::Opcode::SetFragColor && inst.Arg(1).U32() < 3) b.writes[inst.Arg(1).U32()] = &inst;
}

/// Whether every instruction's operands are made before it in the block (the pass's insertion point dominates its uses)
bool defined_before_use(const IR::Block& block) {
    std::unordered_map<const IR::Inst*, size_t> at;
    size_t i = 0;
    for (const IR::Inst& inst : block.Instructions()) at[&inst] = i++;
    for (const IR::Inst& inst : block.Instructions())
        for (size_t a = 0; a < inst.NumArgs(); a++)
            if (!inst.Arg(a).IsImmediate()) {
                const auto it = at.find(inst.Arg(a).InstRecursive());
                if (it == at.end() || it->second >= at[&inst]) return false;
            }
    return true;
}

struct Eval {
    std::array<float, 3> scene;
    float gain, other_gain, peak;
    std::unordered_map<const IR::Inst*, double> memo;
    double operator()(const IR::Value& v) {
        if (v.IsImmediate()) {
            const IR::Value r = v.Resolve();
            if (r.Type() == IR::Type::U1) return r.U1() ? 1.0 : 0.0;
            if (r.Type() == IR::Type::F32) return r.F32();
            return r.U32();
        }
        const IR::Inst* n = v.InstRecursive();
        if (const auto it = memo.find(n); it != memo.end()) return it->second;
        auto a = [&](size_t i) { return float((*this)(n->Arg(i))); };
        float r;
        switch (n->GetOpcode()) {
        case IR::Opcode::GetAttribute: r = scene[int(n->Arg(0).Attribute()) - int(IR::Attribute::Generic0X)]; break;
        case IR::Opcode::GetCbufF32: {
            const u32 at = n->Arg(1).U32();
            r = at == kGain || at == 0 ? gain : at == 16 ? peak : at == kGain + 4 ? other_gain : at == kPeak ? peak : throw std::runtime_error("cbuf");
            break;
        }
        case IR::Opcode::FPAdd32: r = a(0) + a(1); break;
        case IR::Opcode::FPMul32: r = a(0) * a(1); break;
        case IR::Opcode::FPFma32: r = std::fma(a(0), a(1), a(2)); break;
        case IR::Opcode::FPNeg32: r = -a(0); break;
        case IR::Opcode::FPAbs32: r = std::fabs(a(0)); break;
        case IR::Opcode::FPMin32: r = std::fmin(a(0), a(1)); break;
        case IR::Opcode::FPMax32: r = std::fmax(a(0), a(1)); break;
        case IR::Opcode::FPRecip32: r = 1.0f / a(0); break;
        case IR::Opcode::FPLog2: r = std::log2(a(0)); break;
        case IR::Opcode::FPExp2: r = std::exp2(a(0)); break;
        case IR::Opcode::FPSqrt: r = std::sqrt(a(0)); break;
        case IR::Opcode::FPClamp32: r = std::fmin(a(2), std::fmax(a(1), a(0))); break;
        case IR::Opcode::FPSaturate32: r = std::fmin(1.0f, std::fmax(0.0f, a(0))); break;
        case IR::Opcode::SelectF32: r = a(0) != 0.0f ? a(1) : a(2); break;
        case IR::Opcode::FPOrdGreaterThan32: r = a(0) > a(1); break;
        case IR::Opcode::FPOrdLessThan32: r = a(0) < a(1); break;
        case IR::Opcode::FPOrdEqual32: r = a(0) == a(1); break;
        case IR::Opcode::LogicalAnd: r = a(0) != 0.0f && a(1) != 0.0f; break;
        default: throw std::runtime_error("an opcode the fixture does not evaluate");
        }
        return memo[n] = r;
    }
};

// ---- the exponential shape, and the limit's

constexpr float kExponent = -1.44269502162933349609375f;

enum class Tone { Game, NoWord, SecondBank, NoLuminance, EarlyWrite };

/// 1 - e^-x by channel and by luminance, x two textures' light added, then a branch with a colour written on either side
/// (a tone map with an HDR part behind a threshold). Its blocks: entry -> (low, high)
void build_tone(Built& b, Tone shape, std::vector<IR::Inst*>& writes) {
    IR::Block *entry = b.blocks.Create(b.insts), *low = b.blocks.Create(b.insts), *high = b.blocks.Create(b.insts);
    for (IR::Block* x : {entry, low, high}) b.program.blocks.push_back(x), b.program.post_order_blocks.push_back(x);
    entry->AddBranch(low), entry->AddBranch(high);
    b.program.stage = Stage::Fragment;
    IR::IREmitter ir{*entry};
    if (shape == Tone::EarlyWrite) ir.SetFragColor(0, 0, ir.Imm32(0.0f));
    std::array<IR::F32, 3> x, curved;
    for (const int c : {1, 0, 2})
        x[c] = ir.FPAdd(ir.GetAttribute(IR::Attribute(int(IR::Attribute::Generic0X) + c)), ir.Imm32(0.25f));
    const auto curve = [&](const IR::F32& v) {
        return IR::F32{ir.FPAdd(ir.FPNeg(IR::F32{ir.FPExp2(ir.FPMul(v, ir.Imm32(kExponent)))}), ir.Imm32(1.0f))};
    };
    for (const int c : {0, 1, 2}) curved[c] = curve(x[c]);
    const float w1 = shape == Tone::NoLuminance ? 0.7f : 0.586600005626678466796875f;
    const IR::F32 luminance = ir.FPFma(x[2], ir.Imm32(0.1143999993801116943359375f),
                                       ir.FPFma(x[0], ir.Imm32(0.29890000820159912109375f), ir.FPMul(x[1], ir.Imm32(w1))));
    const IR::F32 y = curve(luminance);
    const IR::F32 grade = ir.GetFloatCbuf(ir.Imm32(kBank), ir.Imm32(0));
    const auto colour = [&](IR::IREmitter& at, const IR::F32& k) {
        for (u32 c = 0; c < 3; c++) at.SetFragColor(0, c, at.FPMul(at.FPMul(curved[c], y), k));
    };
    IR::IREmitter a{*low}, z{*high};
    colour(a, grade);
    colour(z, shape == Tone::NoWord ? grade
                                    : a.GetFloatCbuf(a.Imm32(shape == Tone::SecondBank ? kBank + 1 : kBank), a.Imm32(16)));
    for (IR::Block* block : b.program.blocks)
        for (IR::Inst& inst : block->Instructions())
            if (inst.GetOpcode() == IR::Opcode::SetFragColor) writes.push_back(&inst);
}

// (the colour: r * word 0, g + word 4, max(b, exposure): the exposure and the peak are 1)
const uint32_t kWordOps[][4] = {
    {O::kCurveWord, 0, 0, 0}, {O::kCurveWord, 4, 0, 0}, {O::kCurveMul, 0, 5, 0}, {O::kCurveAdd, 1, 6, 0}, {O::kCurveMax, 2, 3, 0},
};

O::CurveSpec tone_spec() {
    O::CurveSpec c = spec(kExponent, 0.29890000820159912109375f);
    c.shape = O::kCurveShapeExponential;
    c.ops = &kWordOps[0][0], c.count = 5;
    return c;
}

void tones() {
    {
        Built b;
        std::vector<IR::Inst*> writes;
        build_tone(b, Tone::Game, writes);
        const char* why = O::CurvePass(b.program, tone_spec());
        if (why) std::fprintf(stderr, "the exponential shape refused: %s\n", why);
        CHECK(why == nullptr && writes.size() == 6);
        // (both paths' colours, the channels told by the luminance: word 0 is the evaluator's gain, word 4 its peak)
        std::unordered_map<const IR::Inst*, size_t> at;
        size_t i = 0;
        for (IR::Block* block : b.program.blocks)
            for (const IR::Inst& inst : block->Instructions()) at[&inst] = i++;
        for (const IR::Inst* w : writes) {
            Eval e{{0.5f, 2.0f, 0.1f}, 0.75f, 0.0f, 5.0f, {}};
            const float want[3] = {(0.5f + 0.25f) * 0.75f, 2.25f + 5.0f, 1.0f};
            CHECK(std::fabs(float(e(w->Arg(2))) - want[w->Arg(1).U32()]) < 1e-5f);
            CHECK(at[w->Arg(2).InstRecursive()] < at[w]);
        }
        CHECK(defined_before_use(*b.program.blocks[0]));
        std::printf("the exponential shape: the curve on every path, its words the program's\n");
    }
    for (const Tone shape : {Tone::NoWord, Tone::SecondBank, Tone::NoLuminance, Tone::EarlyWrite}) {
        Built b;
        std::vector<IR::Inst*> writes;
        build_tone(b, shape, writes);
        std::vector<IR::Value> before;
        for (const IR::Inst* w : writes) before.push_back(w->Arg(2));
        const char* why = O::CurvePass(b.program, tone_spec());
        CHECK(why != nullptr);
        for (size_t i = 0; i < writes.size(); i++) CHECK(writes[i]->Arg(2) == before[i]);
        std::printf("not the exponential shape: left as it is (%s)\n", why);
    }
    for (const int limits : {3, 2}) {
        // (three values limited and times 3.5; another limit of the program's own is times something else)
        Built b;
        IR::Block* block = b.blocks.Create(b.insts);
        b.program.blocks.push_back(block);
        b.program.stage = Stage::Fragment;
        IR::IREmitter ir{*block};
        const IR::F32 own = ir.FPSaturate(ir.GetAttribute(IR::Attribute::Generic0X));
        for (int c = 0; c < 3; c++) {
            const IR::F32 x = ir.FPMul(ir.GetAttribute(IR::Attribute(int(IR::Attribute::Generic0X) + c)), ir.Imm32(0.5f));
            const IR::F32 l = c == 1 ? IR::F32{ir.FPClamp(x, ir.Imm32(0.0f), ir.Imm32(1.0f))} : IR::F32{ir.FPSaturate(x)};
            ir.SetFragColor(0, c, ir.FPAdd(ir.FPMul(c < limits ? l : x, ir.Imm32(3.5f)), ir.FPMul(own, ir.Imm32(0.0f))));
        }
        for (IR::Inst& inst : block->Instructions())
            if (inst.GetOpcode() == IR::Opcode::SetFragColor) b.writes[inst.Arg(1).U32()] = &inst;
        // (between 0 and 2 in the limit's place)
        const uint32_t ops[][4] = {{O::kCurveImm, 0, 0, 0}, {O::kCurveImm, 0x40000000u, 0, 0}, {O::kCurveMax, 0, 5, 0},
                                   {O::kCurveMin, 7, 6, 0}, {O::kCurveMin, 7, 6, 0}, {O::kCurveMin, 7, 6, 0}};
        O::CurveSpec c = spec(3.5f, 1.0f / 3.5f);
        c.shape = O::kCurveShapeLimit, c.ops = &ops[0][0], c.count = 6;
        const char* why = O::CurvePass(b.program, c);
        CHECK((why == nullptr) == (limits == 3));
        if (why) {
            std::printf("not three limits: left as it is (%s)\n", why);
            continue;
        }
        Eval e{{3.0f, -1.0f, 9.0f}, 0.0f, 0.0f, 0.0f, {}};
        const float want[3] = {1.5f * 3.5f, 0.0f, 2.0f * 3.5f};
        for (int i = 0; i < 3; i++) CHECK(std::fabs(float(e(b.writes[i]->Arg(2))) - want[i]) < 1e-5f);
        CHECK(defined_before_use(*block));
        std::printf("the limit's shape: the curve in the limit's place\n");
    }
}

int main() {
    tones();
    {
        Built b;
        build(b, Shape::Game);
        const char* why = Optimization::CurvePass(b.program, spec());
        if (why) std::fprintf(stderr, "the game's shape refused: %s\n", why);
        CHECK(why == nullptr);
        const float cases[][5] = {{0.18f, 0.18f, 0.18f, 1.0f, 4.926f}, {5.0f, 1.0f, 0.2f, 1.0f, 4.0f},
                                  {0.0f, 2.0f, 0.0f, 1.5f, 5.0f},      {40.0f, 3.0f, 9.0f, 0.7f, 10.0f},
                                  {0.0f, 0.0f, 0.0f, 1.0f, 5.0f},      {0.3f, 0.2f, 0.1f, 1.0f, 0.5f}};
        for (const auto& k : cases) {
            Eval e{{k[0], k[1], k[2]}, k[3], 0.0f, k[4], {}};
            const auto want = run_curve(std::array<float, 3>{k[0], k[1], k[2]}, k[3], std::fmax(k[4], 1.0f));
            for (int c = 0; c < 3; c++) {
                const float got = float(e(b.writes[c]->Arg(2)));
                if (!(std::fabs(got - want[c]) <= 1e-5f * std::fmax(1.0f, std::fabs(want[c])))) {
                    std::fprintf(stderr, "channel %d of (%g %g %g) gain %g peak %g: %g, the curve %g\n", c, k[0], k[1], k[2],
                                 k[3], k[4], got, want[c]);
                    return 1;
                }
            }
        }
        std::printf("the fit's shape: the curve, channels by their luminance weights, the peak its own\n");
    }
    {
        Built b;
        build(b, Shape::GainFirst);
        CHECK(Optimization::CurvePass(b.program, spec()) == nullptr);
        Eval e{{2.0f, 1.0f, 0.5f}, 1.0f, 0.0f, 5.0f, {}};
        const auto want = run_curve(std::array<float, 3>{2.0f, 1.0f, 0.5f}, 1.0f, 5.0f);
        for (int c = 0; c < 3; c++) CHECK(std::fabs(float(e(b.writes[c]->Arg(2))) - want[c]) < 1e-5f);
        std::printf("the exposure first in the product: the same\n");
    }
    for (const Shape shape : {Shape::Game, Shape::RedFirst}) {
        Built b;
        build(b, shape);
        CHECK(Optimization::CurvePass(b.program, spec()) == nullptr);
        CHECK(defined_before_use(*b.program.blocks[0]));
        Eval e{{0.6f, 3.0f, 0.1f}, 1.2f, 0.0f, 6.0f, {}};
        const auto want = run_curve(std::array<float, 3>{0.6f, 3.0f, 0.1f}, 1.2f, 6.0f);
        for (int c = 0; c < 3; c++) CHECK(std::fabs(float(e(b.writes[c]->Arg(2))) - want[c]) < 1e-5f);
    }
    std::printf("red written before the other channels' fits: the curve made before the last write, each value before its use\n");
    for (const Shape shape : {Shape::Adapted, Shape::AdaptedFirst, Shape::AdaptedRedFirst}) {
        Built b;
        build(b, shape);
        CHECK(Optimization::CurvePass(b.program, spec()) == nullptr);
        CHECK(defined_before_use(*b.program.blocks[0]));
        for (const float stops : {-4.0f, -1.0f, 0.0f, 0.5f, 1.0f, 3.0f}) {
            const std::array<float, 3> scene{0.6f, 3.0f, 0.1f};
            Eval e{scene, 1.2f, stops, 6.0f, {}};
            const float gain = 1.2f * std::exp2(std::fmin(stops, 1.0f));
            const auto want = run_curve(scene, gain, 6.0f);
            for (int c = 0; c < 3; c++) CHECK(std::fabs(float(e(b.writes[c]->Arg(2))) - want[c]) < 1e-5f);
        }
    }
    std::printf("adapted exposure: complete gain preserved, either product order and early colour write\n");
    for (const Shape shape : {Shape::NoLuminance, Shape::TwoExposures, Shape::DifferentAdaptation,
                              Shape::MixedAdaptation, Shape::NonExposureScale, Shape::AdaptedTwoExposures}) {
        Built b;
        build(b, shape);
        std::array<IR::Value, 3> before;
        for (int c = 0; c < 3; c++) before[c] = b.writes[c]->Arg(2);
        size_t count = 0;
        for (const IR::Inst& inst : b.program.blocks[0]->Instructions()) (void)inst, count++;
        const char* why = Optimization::CurvePass(b.program, spec());
        CHECK(why != nullptr);
        size_t after = 0;
        for (const IR::Inst& inst : b.program.blocks[0]->Instructions()) (void)inst, after++;
        CHECK(after == count);
        for (int c = 0; c < 3; c++) CHECK(b.writes[c]->Arg(2) == before[c]);
        std::printf("%s: left as it is (%s)\n", shape == Shape::NoLuminance ? "no luminance" : "mismatched exposure or unsupported factor", why);
    }
    {   // (another fit's constants, or no curve: left as it is)
        Built b;
        build(b, Shape::Game);
        CHECK(Optimization::CurvePass(b.program, spec(2.5f, 0.03f)) != nullptr);
        O::CurveSpec none = spec();
        none.ops = nullptr, none.count = 0;
        CHECK(Optimization::CurvePass(b.program, none) != nullptr);
        CHECK(Optimization::CurvePass(b.program, spec()) == nullptr);
        std::printf("another fit's FMA, or no curve: left as it is\n");
    }
    std::printf("PASS\n");
}
