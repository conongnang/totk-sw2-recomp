// The motion variant of one of TotK's vertex shaders: from its SPIR-V, a vertex shader that computes only the position, twice:
// once from this frame's uniform blocks (gl_Position, so the draw covers the pixels the game's draw covered), and once from the
// frame before's copies of the blocks that move an object (an output at location 0). A draw made again with it gives, at each pixel
// of a character, an animal or a carried thing, where that point was a frame earlier (vk_totk_motion.cpp).
//
// The method is TotK Recomp's (its per-object motion, vk_mvobj_*), Copyright (c) 2026 Valiantsin Dzerakh, MIT (LICENSE-MIT); there
// the variant comes out of the Maxwell translator, here it is made from the SPIR-V the SM86 translator has already written.
//
// How: the module's one function is cut down to what its position needs (values back from the stores to it, the control flow kept
// whole); the cut function is written twice, every id of the second renamed, its Position the location 0 output, its private
// variables its own and its moving blocks on bindings of their own; and a new entry point calls both. Anything the walk does not
// know, and a position that needs a texture, a storage buffer or a push constant, gives no variant, with its reason: such a draw
// keeps the camera's motion. Plain functions over the words, no Vulkan.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "spirv_unroll.h"

namespace totk_motion {

/// Constant banks (bank = 3 + NVN's uniform binding) that hold what moves: c4 the camera, c5 the bones, c6 and c14 to c16 the
/// terrain's and the grass's, c7 the object's place. The others (materials, wind, lights) stay this frame's in both positions: TotK
/// Recomp found that taking the frame before's of those too gives walls and cliffs motion of their own under a still camera
constexpr uint32_t kMovingBanks = 1u << 4 | 1u << 5 | 1u << 6 | 1u << 7 | 1u << 14 | 1u << 15 | 1u << 16;
constexpr uint32_t kBones = 5, kPlace = 7, kCamera = 4;
constexpr uint32_t kBanks = 19;          // c0 to c18
constexpr uint32_t kThenBinding = 32;    // (the frame before's copy of bank n is binding 32 + n, this frame's binding n)

struct Variant {
    std::vector<uint32_t> spirv;   // empty: none
    const char* why = "";          // why there is none
    uint32_t banks = 0;            // the banks the position reads, a bit each
    uint32_t inputs = 0;           // the vertex attributes it reads, a bit each
};

namespace detail {
using spirv_unroll::Ins;
enum : uint32_t {
    kSource = 3, kSourceContinued = 2, kSourceExtension = 4, kName = 5, kMemberName = 6, kString = 7, kLine = 8, kEntryPoint = 15,
    kExecutionMode = 16, kTypeVoid = 19, kTypeFloat = 22, kTypeVector = 23, kTypePointer = 32, kTypeFunction = 33, kFunction = 54,
    kFunctionParameter = 55, kFunctionEnd = 56, kFunctionCall = 57, kVariable = 59, kLoad = 61, kStore = 62, kCopyMemory = 63,
    kAccessChain = 65, kInBoundsAccessChain = 66, kDecorate = 71, kMemberDecorate = 72, kDecorationGroup = 73, kGroupDecorate = 74,
    kGroupMemberDecorate = 75, kPhi = 245, kLoopMerge = 246, kSelectionMerge = 247, kLabel = 248, kBranch = 249,
    kBranchConditional = 250, kSwitch = 251, kKill = 252, kReturn = 253, kReturnValue = 254, kUnreachable = 255, kNoLine = 317,
    kModuleProcessed = 330, kExecutionModeId = 331, kDecorateId = 332, kDecorateString = 5632, kMemberDecorateString = 5633,
};
enum : uint32_t { kUniformConstant = 0, kInput = 1, kUniform = 2, kOutput = 3, kPrivate = 6, kFunctionClass = 7 };
enum : uint32_t { kDecBuiltIn = 11, kDecLocation = 30, kDecBinding = 33 };

inline uint32_t op_of(const Ins& i) { return i[0] & 0xffff; }
inline Ins make(uint32_t op, std::initializer_list<uint32_t> words) {
    Ins i{uint32_t(words.size() + 1) << 16 | op};
    i.insert(i.end(), words);
    return i;
}
inline std::string text(const Ins& i, size_t at) {
    std::string s;
    for (; at < i.size(); at++)
        for (int b = 0; b < 4; b++) {
            const char c = char(i[at] >> (8 * b));
            if (!c) return s;
            s += c;
        }
    return s;
}
}   // namespace detail

inline Variant make_variant(const std::vector<uint32_t>& in) {
    using namespace detail;
    Variant out;
    const auto no = [&](const char* why) { out.spirv.clear(), out.why = why; return out; };
    if (in.size() < 5 || in[0] != 0x07230203u) return no("not SPIR-V");
    std::vector<Ins> all;
    for (size_t at = 5; at < in.size();) {
        const size_t n = in[at] >> 16;
        if (!n || at + n > in.size()) return no("a cut instruction");
        all.emplace_back(in.begin() + (ptrdiff_t)at, in.begin() + (ptrdiff_t)(at + n));
        at += n;
    }

    // ---- the module's parts: before the function, and the function ----
    size_t from = all.size(), to = all.size();
    std::unordered_map<uint32_t, uint32_t> class_of;                // a global variable's storage class
    std::unordered_map<uint32_t, uint32_t> binding, location, builtin;
    std::unordered_map<uint32_t, uint32_t> bank_of;                 // a uniform variable's bank, by its name (cN)
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> vector, pointer;   // (element, count), (class, type)
    uint32_t void_type = 0, function_type = 0, entry = 0, position = 0, position_pointer = 0;
    for (size_t k = 0; k < all.size(); k++) {
        const Ins& i = all[k];
        const uint32_t op = op_of(i);
        const auto has = [&](size_t n) { return i.size() >= n; };
        if (op == kFunction) {
            if (from != all.size()) return no("more than one function");
            from = k;
        } else if (op == kFunctionEnd) to = k + 1;
        else if (op == kFunctionParameter) return no("a function with parameters");
        else if (op == kEntryPoint && has(4)) {
            if (entry || i[1] != 0) return no("not one vertex entry point");
            entry = i[2];
        } else if (op == kTypeVoid && has(2)) void_type = i[1];
        else if (op == kTypeFunction && i.size() == 3 && i[2] == void_type) function_type = i[1];
        else if (op == kTypeVector && has(4)) vector[i[1]] = {i[2], i[3]};
        else if (op == kTypePointer && has(4)) pointer[i[1]] = {i[2], i[3]};
        else if (op == kDecorate && has(4) && i[2] == kDecBinding) binding[i[1]] = i[3];
        else if (op == kDecorate && has(4) && i[2] == kDecLocation) location[i[1]] = i[3];
        else if (op == kDecorate && has(4) && i[2] == kDecBuiltIn) builtin[i[1]] = i[3];
        else if (op == kDecorationGroup || op == kGroupDecorate || op == kGroupMemberDecorate) return no("decoration groups");
        else if (op == kName && has(3)) {
            const std::string s = text(i, 2);
            if (s.size() >= 2 && s.size() <= 3 && s[0] == 'c' && s[1] >= '0' && s[1] <= '9' && (s.size() == 2 || (s[2] >= '0' && s[2] <= '9')))
                bank_of[i[1]] = (uint32_t)std::stoul(s.substr(1));
        } else if (op == kVariable && has(4) && from == all.size()) {
            class_of[i[2]] = i[3];
            if (i[3] == kOutput)
                if (const auto b = builtin.find(i[2]); b != builtin.end() && b->second == 0) {
                    if (position) return no("two positions");
                    position = i[2], position_pointer = i[1];
                }
        }
    }
    if (from == all.size() || to != all.size() || to <= from + 2 || all[from].size() != 5 || all[from][2] != entry || !function_type)
        return no("no plain main");
    if (!position) return no("no position of its own");
    {
        const auto p = pointer.find(position_pointer);
        if (p == pointer.end()) return no("no position of its own");
        const auto v = vector.find(p->second.second);
        if (v == vector.end() || v->second.second != 4) return no("a position that is not a vec4");
    }

    // ---- what the position needs ----
    const size_t n = to - from;
    std::unordered_map<uint32_t, size_t> made_by;       // an id of the function: its instruction
    std::vector<std::vector<uint32_t>> uses(n);         // the ids an instruction names, its own result left out
    std::vector<uint32_t> result(n, 0), base(n, 0);     // base: the variable a load, store or access chain is of
    std::unordered_map<uint32_t, std::vector<size_t>> stores;   // a variable's stores
    std::unordered_map<uint32_t, uint32_t> root;        // a pointer made in the function: the variable it is into
    for (size_t k = 0; k < n; k++) {
        Ins& i = all[from + k];
        const uint32_t op = op_of(i);
        if (op == kFunctionCall || op == kReturnValue || op == kKill || op == kCopyMemory) return no("a call, a kill or a copy of memory");
        if (!spirv_unroll::for_each_id(i, [&](uint32_t& id, bool is_result) {
                if (is_result) result[k] = id;
                else uses[k].push_back(id);
            }))
            return no("an instruction that is not known");
        if (result[k]) made_by[result[k]] = k;
        const auto variable = [&](uint32_t p) {
            const auto r = root.find(p);
            return r != root.end() ? r->second : class_of.count(p) ? p : 0u;
        };
        if (op == kVariable) root[i[2]] = i[2], class_of[i[2]] = kFunctionClass;
        else if (op == kAccessChain || op == kInBoundsAccessChain) {
            if (const uint32_t v = variable(i[3])) root[i[2]] = v;
        } else if (op == kLoad) base[k] = variable(i[3]);
        else if (op == kStore) {
            base[k] = variable(i[1]);
            if (base[k]) stores[base[k]].push_back(k);   // (a store through any other pointer writes memory: left out)
        }
    }
    std::vector<uint8_t> live(n, 0);
    std::unordered_set<uint32_t> read;   // the variables whose contents are needed
    std::unordered_set<uint32_t> globals;   // the ids of the module's own part the kept function names
    std::vector<size_t> work;
    const auto keep = [&](size_t k) { if (!live[k]) live[k] = 1, work.push_back(k); };
    const auto need = [&](uint32_t v) {
        if (!read.insert(v).second) return;
        if (const auto s = stores.find(v); s != stores.end())
            for (const size_t k : s->second) keep(k);
    };
    need(position);
    for (size_t k = 0; k < n; k++) {
        const uint32_t op = op_of(all[from + k]);
        if (op == kFunction || op == kFunctionEnd || (op >= kLoopMerge && op <= kUnreachable)) keep(k);
    }
    while (!work.empty()) {
        const size_t k = work.back();
        work.pop_back();
        if (op_of(all[from + k]) == kLoad) {
            if (!base[k]) return no("a read through a pointer that is not a variable's");
            need(base[k]);
        }
        for (const uint32_t id : uses[k])
            if (const auto m = made_by.find(id); m != made_by.end()) keep(m->second);
            else globals.insert(id);
    }
    for (size_t k = 0; k < n; k++) {   // (nothing that writes memory, or reads it but from a variable, may be left)
        if (!live[k]) continue;
        const uint32_t op = op_of(all[from + k]);
        if (op >= 86 && op <= 107) return no("a texture");
        if ((op >= 227 && op <= 242) || op == 224 || op == 225) return no("an atomic or a barrier");
    }
    for (const uint32_t id : globals) {
        const auto c = class_of.find(id);
        if (c == class_of.end()) continue;
        switch (c->second) {
        case kInput:
            if (const auto l = location.find(id); l != location.end()) {
                if (l->second >= 16) return no("an attribute past 15");
                out.inputs |= 1u << l->second;
            } else if (!builtin.count(id)) return no("an input of no kind");
            break;
        case kUniform: {
            const auto b = bank_of.find(id);
            if (b == bank_of.end() || b->second >= kBanks || !binding.count(id)) return no("a uniform block that is not a bank");
            out.banks |= 1u << b->second;
            break;
        }
        case kUniformConstant: return no("a texture");
        case kPrivate: break;
        case kOutput: break;   // (an output it reads back; made private below)
        default: return no("a storage buffer or a push constant");
        }
    }
    if (!(out.banks >> kCamera & 1)) return no("no camera");

    // ---- the variant ----
    uint32_t bound = in[3];
    const uint32_t shift = bound;   // (the second function's ids: the first's and this)
    if (bound > 0x100000u) return no("too many ids");
    bound *= 2;
    const uint32_t main_id = bound++, main_label = bound++, call_a = bound++, call_b = bound++, then_out = bound++;
    // Each global variable of the kept function, in the first and in the second function: shared, or one each
    std::unordered_map<uint32_t, uint32_t> second;
    std::unordered_set<uint32_t> made_private;
    for (const uint32_t id : globals) {
        const auto c = class_of.find(id);
        if (c == class_of.end()) continue;
        if (id == position) second[id] = then_out;
        else if (c->second == kPrivate) second[id] = id + shift;
        else if (c->second == kOutput) made_private.insert(id), second[id] = id + shift;
        else if (c->second == kUniform && (kMovingBanks >> bank_of[id] & 1)) second[id] = id + shift;
    }
    // (an output read back would need its pointers' class changed: no program of the game's has one its position needs)
    if (!made_private.empty()) return no("another output read back");
    const auto rename = [&](Ins& i) {
        spirv_unroll::for_each_id(i, [&](uint32_t& id, bool) {
            if (const auto s = second.find(id); s != second.end()) id = s->second;
            else if (made_by.count(id)) id += shift;
        });
    };
    std::vector<Ins> mod;
    std::vector<uint32_t> interface;
    for (const uint32_t id : globals)
        if (class_of.count(id)) {
            interface.push_back(id);
            if (const auto s = second.find(id); s != second.end()) interface.push_back(s->second);
        }
    const auto kept_value = [&](uint32_t id) {   // (what a decoration may still name)
        const auto m = made_by.find(id);
        if (m != made_by.end()) return live[m->second] != 0;
        return !class_of.count(id) || globals.count(id) != 0;
    };
    bool said_position = false;
    for (size_t k = 0; k < from; k++) {
        const Ins& i = all[k];
        const uint32_t op = op_of(i);
        switch (op) {
        case kSource: case kSourceContinued: case kSourceExtension: case kName: case kMemberName: case kString: case kLine:
        case kNoLine: case kModuleProcessed:
            continue;
        case kEntryPoint: {
            Ins e = make(kEntryPoint, {0, main_id, 0x6e69616du, 0});   // ("main")
            e.insert(e.end(), interface.begin(), interface.end());
            e[0] = uint32_t(e.size()) << 16 | kEntryPoint;
            mod.push_back(e);
            continue;
        }
        case kExecutionMode: case kExecutionModeId: {
            Ins e = i;
            e[1] = main_id;
            mod.push_back(e);
            continue;
        }
        case kDecorate: case kDecorateId: case kDecorateString: {
            if (!kept_value(i[1])) continue;
            const bool bind = i[2] == kDecBinding && bank_of.count(i[1]) && class_of.count(i[1]);
            Ins a = i;
            if (bind) a[3] = bank_of[i[1]];
            if (class_of.count(i[1]) && class_of[i[1]] == kUniform && i[2] == 34) a[3] = 0;   // (DescriptorSet)
            mod.push_back(a);
            if (i[1] == position) {
                if (!said_position) mod.push_back(make(kDecorate, {then_out, kDecLocation, 0}));
                said_position = true;
                continue;   // (Position's own: BuiltIn, Invariant)
            }
            const auto s = second.find(i[1]);
            if (s == second.end() && !made_by.count(i[1])) continue;
            a[1] = s != second.end() ? s->second : i[1] + shift;
            if (bind) a[3] += kThenBinding;
            mod.push_back(a);
            continue;
        }
        case kVariable: {
            if (!globals.count(i[2])) continue;
            mod.push_back(i);
            if (const auto s = second.find(i[2]); s != second.end()) {
                Ins b = i;
                b[2] = s->second;
                mod.push_back(b);
            }
            continue;
        }
        default: mod.push_back(i);
        }
    }
    mod.push_back(make(kFunction, {void_type, main_id, 0, function_type}));
    mod.push_back(make(kLabel, {main_label}));
    mod.push_back(make(kFunctionCall, {void_type, call_a, entry}));
    mod.push_back(make(kFunctionCall, {void_type, call_b, entry + shift}));
    mod.push_back(make(kReturn, {}));
    mod.push_back(make(kFunctionEnd, {}));
    for (int copy = 0; copy < 2; copy++)
        for (size_t k = 0; k < n; k++) {
            if (!live[k]) continue;
            Ins i = all[from + k];
            if (copy) rename(i);
            mod.push_back(std::move(i));
        }
    out.spirv = {in[0], in[1], in[2], bound, in[4]};
    for (const Ins& i : mod) out.spirv.insert(out.spirv.end(), i.begin(), i.end());
    return out;
}

}   // namespace totk_motion
