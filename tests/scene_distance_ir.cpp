// SPDX-License-Identifier: GPL-3.0-or-later
// The scene distance pass (ir_opt/scene_distance_pass.h) on synthetic fragment programs: the distance made of one of four gathered depths,
// near / (1 - depth (1 - near / far)), comes from the distance stored beside it where the two agree, and stays the program's own where
// they do not or nothing is stored; shapes that are not that conversion are left as they are. The pass's IR is interpreted here.
// tests/test_scene_distance.py builds and runs it.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <unordered_map>
#include "shader_recompiler/frontend/ir/ir_emitter.h"
#include "shader_recompiler/frontend/ir/program.h"
#include "shader_recompiler/object_pool.h"
#include "shader_recompiler/ir_opt/scene_distance_pass.h"

using namespace Shader;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)

constexpr float kN = 0.1f, kF = 25000.0f;   // (TotK's near and far)

// (NotNegated: 1 + depth k; OtherConstant: another word of the bank; NoUnit: a distance in another measure; Sampled: no gather;
// Compare: a depth compare's texture; Twice: two of the depths converted; Vertex: another stage)
enum class Shape { Game, NotNegated, OtherConstant, NoUnit, Sampled, Compare, Twice, Vertex };

struct Built {
    ObjectPool<IR::Inst> insts{256};
    ObjectPool<IR::Block> blocks{4};
    IR::Program program;
    IR::Inst* out{};       // (the distance it writes)
    IR::Inst* farthest{};  // (and what it makes of the farthest of the four, for its table of distances)
};

void build(Built& b, Shape shape) {
    IR::Block* block = b.blocks.Create(b.insts);
    b.program.blocks.push_back(block);
    b.program.post_order_blocks.push_back(block);
    b.program.stage = shape == Shape::Vertex ? Stage::VertexB : Stage::Fragment;
    b.program.info.constant_buffer_mask |= 1u << 3;
    TextureDescriptor d{};
    d.type = TextureType::Color2D, d.cbuf_index = 2, d.cbuf_offset = 0x20, d.count = 1;
    b.program.info.texture_descriptors.push_back(d);
    IR::IREmitter ir{*block};
    const IR::Value at = ir.CompositeConstruct(ir.GetAttribute(IR::Attribute::Generic0X), ir.GetAttribute(IR::Attribute::Generic0Y));
    IR::TextureInstInfo info{};
    info.type.Assign(TextureType::Color2D);
    info.is_depth.Assign(shape == Shape::Compare);
    const IR::Value depths = shape == Shape::Sampled ? ir.ImageSampleImplicitLod(ir.Imm32(0u), at, IR::F32{}, IR::Value{}, IR::F32{}, info)
                                                     : ir.ImageGather(ir.Imm32(0u), at, IR::Value{}, IR::Value{}, info);
    // (as TexturePass leaves them)
    depths.InstRecursive()->ReplaceOpcode(shape == Shape::Sampled ? IR::Opcode::ImageSampleImplicitLod : IR::Opcode::ImageGather);
    const auto texel = [&](u32 i) { return IR::F32{ir.CompositeExtract(depths, i)}; };
    const auto constant = [&](u32 offset) { return ir.GetFloatCbuf(ir.Imm32(3), ir.Imm32(offset)); };
    const auto over_near = [&](const IR::F32& depth) {
        // (as the game's: through its bits, the sign turned there)
        const IR::U32 bits = ir.BitCast<IR::U32>(depth);
        const IR::F32 turned = ir.BitCast<IR::F32>(shape == Shape::NotNegated ? bits : IR::U32{ir.BitwiseXor(bits, ir.Imm32(0x80000000u))});
        return IR::F32{ir.FPRecip(IR::F32{ir.FPFma(turned, constant(shape == Shape::OtherConstant ? 0x10 : 0x0C), ir.Imm32(1.0f))})};
    };
    const auto distance = [&](const IR::F32& over) {
        if (shape == Shape::NoUnit) return IR::F32{ir.FPMul(over, constant(0x10))};
        return IR::F32{ir.FPFma(over, constant(0x1C), IR::F32{ir.FPNeg(constant(0x1C))})};
    };
    const IR::F32 nearest = ir.FPMax(IR::F32{ir.FPMax(texel(0), texel(1))}, IR::F32{ir.FPMax(texel(2), texel(3))});
    const IR::F32 table = distance(over_near(nearest));
    b.farthest = table.InstRecursive();
    ir.SetFragColor(1, 0, table);
    if (shape == Shape::Twice) ir.SetFragColor(1, 1, distance(over_near(texel(1))));
    const IR::F32 one{ir.Select(ir.FPEqual(texel(3), ir.Imm32(1.0f)), ir.Imm32(1.0f), distance(over_near(texel(3))))};
    b.out = one.InstRecursive();
    ir.SetFragColor(0, 0, one);
}

struct Eval {
    float depth[4], stored[4];
    std::unordered_map<const IR::Inst*, float> memo;
    float operator()(const IR::Value& v) {
        if (v.IsImmediate()) {
            const IR::Value r = v.Resolve();
            return r.Type() == IR::Type::F32 ? r.F32() : r.Type() == IR::Type::U1 ? float(r.U1()) : std::bit_cast<float>(r.U32());
        }
        const IR::Inst* n = v.InstRecursive();
        if (const auto it = memo.find(n); it != memo.end()) return it->second;
        const auto a = [&](size_t i) { return (*this)(n->Arg(i)); };
        float r;
        switch (n->GetOpcode()) {
        case IR::Opcode::CompositeExtractF32x4: {
            const IR::Inst* image = n->Arg(0).InstRecursive();
            const bool second = image->Flags<IR::TextureInstInfo>().descriptor_index == 1;
            r = (second ? stored : depth)[n->Arg(1).U32()];
            break;
        }
        case IR::Opcode::GetCbufF32: {
            const u32 at = n->Arg(1).U32();
            CHECK(n->Arg(0).U32() == 3);
            r = at == 0x10 ? 0.5f : at == 0x0C ? 1.0f - kN / kF : at == 0x1C ? kN / (kF - kN) : throw std::runtime_error("cbuf");
            break;
        }
        case IR::Opcode::BitCastU32F32:
        case IR::Opcode::BitCastF32U32: r = a(0); break;
        case IR::Opcode::BitwiseXor32: r = std::bit_cast<float>(std::bit_cast<u32>(a(0)) ^ std::bit_cast<u32>(a(1))); break;
        case IR::Opcode::FPMax32: r = std::fmax(a(0), a(1)); break;
        case IR::Opcode::FPOrdEqual32: r = a(0) == a(1); break;
        case IR::Opcode::FPAdd32: r = a(0) + a(1); break;
        case IR::Opcode::FPMul32: r = a(0) * a(1); break;
        case IR::Opcode::FPFma32: r = std::fma(a(0), a(1), a(2)); break;
        case IR::Opcode::FPAbs32: r = std::fabs(a(0)); break;
        case IR::Opcode::FPNeg32: r = -a(0); break;
        case IR::Opcode::FPRecip32: r = 1.0f / a(0); break;
        case IR::Opcode::SelectF32: r = a(0) != 0.0f ? a(1) : a(2); break;
        case IR::Opcode::FPOrdLessThanEqual32: r = a(0) <= a(1); break;
        default: throw std::runtime_error("an opcode the fixture does not evaluate");
        }
        return memo[n] = r;
    }
};

float depth_at(double distance) { return float((1.0 - kN / distance) / (1.0 - double(kN) / kF)); }
float stored_at(double distance) { return float((distance - kN) / (double(kF) - kN)); }

/// The distance the program writes, in metres, for a pixel at one distance (its three neighbours elsewhere), another stored beside it;
/// or with the depth itself bound for want of one
float run(const Built& b, double distance, double stored, bool has_stored = true) {
    Eval e;
    for (int i = 0; i < 4; i++) {
        const double at = i == 3 ? 1.0 : 0.6;
        e.depth[i] = depth_at(distance * at), e.stored[i] = has_stored ? stored_at(stored * at) : e.depth[i];
    }
    return e(IR::Value{b.out}) * (kF - kN) + kN;
}

bool defined_before_use(const IR::Program& program) {
    std::unordered_map<const IR::Inst*, size_t> at;
    size_t i = 0;
    for (const IR::Block* block : program.blocks)
        for (const IR::Inst& inst : block->Instructions()) at[&inst] = i++;
    for (const IR::Block* block : program.blocks)
      for (const IR::Inst& inst : block->Instructions())
        for (size_t k = 0; k < inst.NumArgs(); k++)
            if (!inst.Arg(k).IsImmediate() && !inst.Arg(k).IsEmpty() && at.at(inst.Arg(k).InstRecursive()) >= at.at(&inst)) return false;
    return true;
}

int main() {
    Built game, before;
    build(game, Shape::Game), build(before, Shape::Game);
    CHECK(Optimization::SceneDistancePass(game.program));
    CHECK(defined_before_use(game.program));
    const auto& textures = game.program.info.texture_descriptors;
    CHECK(textures.size() == 2 && !textures[0].scene_distance && textures[1].scene_distance);
    CHECK(textures[1].cbuf_index == 2 && textures[1].cbuf_offset == 0x20);   // (the depth's handle: the renderer finds the distance by it)

    std::mt19937 rng(3);
    double worst_before = 0, worst_after = 0;
    std::uniform_real_distribution<double> cliff(2500, 2700);
    for (int i = 0; i < 3000; i++) {
        const double d = cliff(rng);
        worst_before = std::max(worst_before, std::fabs(run(before, d, d) - d));
        worst_after = std::max(worst_after, std::fabs(run(game, d, d) - d));
    }
    std::printf("a cliff 2.6 km away is placed %.2f m off at worst from the depth, %.4f m from the stored distance\n", worst_before, worst_after);
    CHECK(worst_before > 1.0 && worst_after < 0.02);
    for (const double d : {0.15, 1.0, 12.0, 160.0, 900.0, 5000.0}) {
        CHECK(std::fabs(run(game, d, d) - d) < 0.005 + d * 1e-5);     // (near and far alike)
        CHECK(run(game, d, d * 0.8) == run(before, d, d));           // (another surface's distance: the depth's stands)
        CHECK(run(game, d, d * 1.3) == run(before, d, d));
        CHECK(run(game, d, d, false) == run(before, d, d));          // (the depth bound in its place: the same)
    }
    Eval sky, sky_before, table, table_before;
    for (int i = 0; i < 4; i++) {
        sky.depth[i] = sky_before.depth[i] = 1.0f, sky.stored[i] = sky_before.stored[i] = 0.3f;
        table.depth[i] = table_before.depth[i] = depth_at(700 + 30 * i), table.stored[i] = table_before.stored[i] = stored_at(700 + 30 * i);
    }
    CHECK(sky(IR::Value{game.out}) == 1.0f && sky_before(IR::Value{before.out}) == 1.0f);
    CHECK(table(IR::Value{game.farthest}) == table_before(IR::Value{before.farthest}));   // (the farthest of the four is left as it is)

    for (const Shape s : {Shape::NotNegated, Shape::OtherConstant, Shape::NoUnit, Shape::Sampled, Shape::Compare, Shape::Twice, Shape::Vertex}) {
        Built other;
        build(other, s);
        const size_t insts = other.program.blocks.front()->Instructions().size();
        CHECK(!Optimization::SceneDistancePass(other.program));
        CHECK(other.program.info.texture_descriptors.size() == 1 && other.program.blocks.front()->Instructions().size() == insts);
    }
    std::puts("PASS");
}
