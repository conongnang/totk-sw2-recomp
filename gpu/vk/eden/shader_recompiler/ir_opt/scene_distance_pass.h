// SPDX-License-Identifier: GPL-3.0-or-later
// (TotK NS2E) The far shadows' distance from the game's own precise one. TotK makes a half-size picture of the scene's distance for its
// half-size lighting: it gathers the depth, takes one of the four, and converts it, near / (1 - depth (1 - near / far)). With the near
// plane at 0.1 m a step of that depth (32-bit float, just under 1) is worth 0.6 m at 1 km and 4 m at 2.6 km, and which step a pixel
// gets changes with every move of the camera. The shadow of far cliffs is looked up at that distance, so it flickered while Link
// walked, plainly seen when the fog is cleared. The scene's passes also write each pixel's distance as such, (distance - near) /
// (far - near) in their eighth target, good to a millimetre there: what the half-size picture is to hold.
//
// This pass has the program gather that one too, at the same place, from a texture the renderer binds (TextureDescriptor::
// scene_distance: gpu/vk/scene_distance.h), and take it where it agrees with the depth's to within kSteps steps of it. Where it does
// not, a pixel drawn into the depth alone or no such texture (the depth itself is bound, then), the game's own stands.

#pragma once

#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include "shader_recompiler/frontend/ir/ir_emitter.h"
#include "shader_recompiler/frontend/ir/program.h"

namespace Shader::Optimization {

namespace scene_distance_detail {

constexpr u32 kViewBank = 3;      // (the view's constants for the passes over the whole picture, and in them:)
constexpr u32 kDepthScale = 0x0C; // 1 - near / far
constexpr u32 kUnit = 0x1C;       // near / (far - near)
constexpr float kSteps = 16.0f;   // (a vertex's depth is off by up to two, a triangle's slope adds its own)
constexpr float kStep = 0x1p-24f; // (a float's, from 0.5 to 1)

/// The instruction behind identities, bit casts and sign changes; negated: whether the sign changes on the way
inline IR::Inst* Peel(const IR::Value& v, bool& negated) {
    IR::Value at{v};
    while (!at.IsImmediate()) {
        IR::Inst* const inst{at.InstRecursive()};
        switch (inst->GetOpcode()) {
        case IR::Opcode::BitCastU32F32:
        case IR::Opcode::BitCastF32U32:
            break;
        case IR::Opcode::FPNeg32:
            negated = !negated;
            break;
        case IR::Opcode::BitwiseXor32:
            if (!inst->Arg(1).IsImmediate() || inst->Arg(1).U32() != 0x80000000u) return inst;
            negated = !negated;
            break;
        default:
            return inst;
        }
        at = inst->Arg(0);
    }
    return nullptr;
}

inline bool IsCbuf(const IR::Inst* inst, u32 offset) {
    return inst && (inst->GetOpcode() == IR::Opcode::GetCbufF32 || inst->GetOpcode() == IR::Opcode::GetCbufU32) &&
           inst->Arg(0).IsImmediate() && inst->Arg(0).U32() == kViewBank && inst->Arg(1).IsImmediate() && inst->Arg(1).U32() == offset;
}

struct Conversion {
    IR::Inst* reciprocal;   // (1 / (1 - depth (1 - near / far)): the distance over near)
    IR::Block* block;
    IR::Inst* gather;       // (the depth's)
    u32 component;
};

inline std::optional<Conversion> Match(IR::Inst& inst, IR::Block* block) {
    if (inst.GetOpcode() != IR::Opcode::FPRecip32) return std::nullopt;
    bool negated{false};
    const IR::Inst* const sum{Peel(inst.Arg(0), negated)};
    if (!sum || negated || sum->GetOpcode() != IR::Opcode::FPFma32) return std::nullopt;
    const IR::Value one{sum->Arg(2).Resolve()};
    if (!one.IsImmediate() || one.Type() != IR::Type::F32 || one.F32() != 1.0f) return std::nullopt;
    const IR::Inst* depth{Peel(sum->Arg(0), negated)};
    const IR::Inst* scale{Peel(sum->Arg(1), negated)};
    if (!negated) return std::nullopt;   // (one of the two factors with its sign changed: 1 less their product)
    if (IsCbuf(depth, kDepthScale)) std::swap(depth, scale);
    if (!IsCbuf(scale, kDepthScale) || !depth || depth->GetOpcode() != IR::Opcode::CompositeExtractF32x4 || !depth->Arg(1).IsImmediate() ||
        depth->Arg(0).IsImmediate())
        return std::nullopt;
    IR::Inst* const gather{depth->Arg(0).InstRecursive()};
    if (gather->GetOpcode() != IR::Opcode::ImageGather) return std::nullopt;
    const auto info{gather->Flags<IR::TextureInstInfo>()};
    if (info.type.Value() != TextureType::Color2D || info.is_depth || info.gather_component != 0) return std::nullopt;
    return Conversion{&inst, block, gather, depth->Arg(1).U32()};
}

/// Whether the program makes distances of it as that target's: times near / (far - near), less that
inline bool ReadsUnit(const IR::Program& program) {
    for (const IR::Block* block : program.blocks)
        for (const IR::Inst& inst : block->Instructions())
            if (IsCbuf(&inst, kUnit)) return true;
    return false;
}

} // namespace scene_distance_detail

/// The distance a fragment program makes of one gathered depth, from the scene's own distance where they agree: whether it did
inline bool SceneDistancePass(IR::Program& program) {
    using namespace scene_distance_detail;
    if (program.stage != Stage::Fragment || !((program.info.constant_buffer_mask >> kViewBank) & 1)) return false;
    std::optional<Conversion> found;
    for (IR::Block* block : program.blocks)
        for (IR::Inst& inst : block->Instructions())
            if (const auto c{Match(inst, block)}) {
                if (found) return false;   // (the program has the one)
                found = c;
            }
    if (!found || !ReadsUnit(program)) return false;
    auto& textures{program.info.texture_descriptors};
    auto info{found->gather->Flags<IR::TextureInstInfo>()};
    const TextureDescriptor& depth{textures[info.descriptor_index]};
    if (depth.count != 1 || depth.is_integer || depth.is_multisample) return false;
    TextureDescriptor distance{depth};   // (the depth's handle: the renderer finds the distance by it)
    distance.scene_distance = true;
    info.descriptor_index.Assign(static_cast<u32>(textures.size()));
    textures.push_back(distance);

    std::vector<std::pair<IR::Inst*, size_t>> uses;
    for (IR::Block* block : program.blocks)
        for (IR::Inst& inst : block->Instructions())
            for (size_t i = 0; i < inst.NumArgs(); i++)
                if (inst.GetOpcode() != IR::Opcode::Identity && !inst.Arg(i).IsImmediate() && !inst.Arg(i).IsEmpty() &&
                    inst.Arg(i).InstRecursive() == found->reciprocal)
                    uses.emplace_back(&inst, i);
    IR::IREmitter ir{*found->block, std::next(found->block->Instructions().iterator_to(*found->reciprocal))};
    const IR::Inst& gather{*found->gather};
    const IR::Value taken{ir.ImageGather(gather.Arg(0), gather.Arg(1), gather.Arg(2), gather.Arg(3), info)};
    taken.InstRecursive()->ReplaceOpcode(IR::Opcode::ImageGather);   // (TexturePass has run: it names its texture by the index)
    const IR::F32 game{IR::Value{found->reciprocal}};
    const IR::F32 stored{ir.CompositeExtract(taken, found->component)};
    // (stored (far - near) / near + 1: the distance over near, as the game's)
    const IR::F32 per_unit{ir.FPRecip(IR::F32{ir.GetFloatCbuf(ir.Imm32(kViewBank), ir.Imm32(kUnit))})};
    const IR::F32 precise{ir.FPFma(stored, per_unit, ir.Imm32(1.0f))};
    // (a step of the depth moves the game's by its square times the step)
    const IR::F32 room{ir.FPMul(IR::F32{ir.FPMul(game, game)}, ir.Imm32(kSteps * kStep))};
    const IR::F32 apart{ir.FPAbs(IR::F32{ir.FPAdd(precise, IR::F32{ir.FPNeg(game)})})};
    const IR::F32 distance_over_near{ir.Select(ir.FPLessThanEqual(apart, room), precise, game)};
    for (const auto& [inst, i] : uses) inst->SetArg(i, distance_over_near);
    return true;
}

} // namespace Shader::Optimization
