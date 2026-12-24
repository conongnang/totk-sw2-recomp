// (RX_VK_DISCARD_ENDS=1) A translated fragment program's discards that end the pixel. Eden emits every KIL as
// OpDemoteToHelperInvocation: the pixel's writes are dropped, but it runs the rest of the shader, because its three
// neighbours may still take a derivative that needs its values. Where none can follow, that work is for nothing, and
// alpha-tested grass and leaves are mostly such pixels. Here, as the driver is handed the module, such a demote becomes
// OpKill. The kept programs, their stamp and every cache of them stay as they are: only the driver sees the changed words.
//
// The rule is TotK Recomp's (c8b88f7, runtime/vk_pipeline.c; MIT, Copyright (c) 2026 Valiantsin Dzerakh): a discard is
// demoted only where something needing its neighbours follows it. The code is new: what follows is asked of the
// function's control flow, loops included, and calls are looked into.
//
// A discard stays a demote when one of these can still run after it: a derivative, a sample or a query with an implicit
// level of detail, an operation on the quad or the subgroup, an interlock, a question whether the pixel is a helper. (A
// storage write after it needs no rule: a demoted pixel's is dropped, an ended one's never made.) Also when it is not in
// the entry function, or where a loop's own blocks would be cut.
#pragma once
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace end_discards {

struct Count {
    uint32_t discards = 0, ended = 0;
};

/// The pixel's neighbours, or its subgroup, may be asked for a value by this instruction
inline bool needs_neighbours(uint32_t op) {
    switch (op) {
    case 87: case 89: case 91: case 93:       // OpImageSample{,Proj}{,Dref}ImplicitLod
    case 305: case 307: case 309: case 311:   // OpImageSparseSample... the same four
    case 105:                                 // OpImageQueryLod
    case 5283:                                // OpImageSampleFootprintNV
    case 5381:                                // OpIsHelperInvocationEXT
    case 5296:                                // OpGroupNonUniformPartitionNV
    case 5364: case 5365:                     // Op{Begin,End}InvocationInterlockEXT
        return true;
    default:
        return (op >= 207 && op <= 215) ||     // OpDPdx .. OpFwidthCoarse
               (op >= 261 && op <= 271) ||     // OpGroup...
               (op >= 333 && op <= 366) ||     // OpGroupNonUniform...
               (op >= 4421 && op <= 4432) ||   // OpSubgroup...KHR, OpGroupNonUniformRotateKHR
               (op >= 5000 && op <= 5012) ||   // the AMD group operations
               op == 5110 || op == 5111 ||     // OpGroupNonUniformQuad{All,Any}KHR
               (op >= 5571 && op <= 5580);     // the Intel subgroup operations
    }
}

/// The module `code` (n words) with those discards ending the pixel, in *out; false: nothing to change, out untouched
inline bool rewrite(const uint32_t* code, size_t n, std::vector<uint32_t>* out, Count* count = nullptr) {
    constexpr uint32_t kDemote = 5380, kKill = 252, kLabel = 248;
    if (n < 5 || code[0] != 0x07230203) return false;
    struct Block {
        uint32_t label = 0;
        size_t begin = 0, end = 0;        // (its words, from its label to the next one)
        std::vector<uint32_t> to;         // (blocks of the function, by label; a switch's literals may add some: more kept)
        std::vector<size_t> demotes;
        size_t loop_merge = 0;            // (its OpLoopMerge, when it heads a loop)
    };
    struct Function {
        std::vector<Block> blocks;
        std::vector<uint32_t> calls;
        bool needs = false;
    };
    std::unordered_map<uint32_t, Function> functions;
    uint32_t entry = 0, now = 0;
    Function* f = nullptr;
    size_t demotes = 0;
    for (size_t i = 5; i < n;) {
        const uint32_t op = code[i] & 0xffff, words = code[i] >> 16;
        if (!words || words > n - i) return false;
        if (op == 15 && words >= 3) {   // (OpEntryPoint: 4 is Fragment)
            if (code[i + 1] != 4 || entry) return false;
            entry = code[i + 2];
        } else if (op == 54 && words >= 3) {
            now = code[i + 2], f = &functions[now];
        } else if (op == 56) {
            f = nullptr;
        } else if (f && op == kLabel && words == 2) {
            f->blocks.push_back({code[i + 1], i, 0, {}, {}, 0});
        }
        if (f && !f->blocks.empty()) {
            Block& b = f->blocks.back();
            b.end = i + words;
            if (op == kDemote) b.demotes.push_back(i), demotes++;
            if (op == 246 && words >= 4) b.loop_merge = i;
            if (op == 57 && words >= 4) f->calls.push_back(code[i + 3]);
            if (needs_neighbours(op)) f->needs = true;
            if (op == 249 || op == 250 || op == 251)
                for (uint32_t w = 1; w < words; w++) b.to.push_back(code[i + w]);
        }
        i += words;
    }
    if (count) count->discards = (uint32_t)demotes;
    if (!demotes || !entry || !functions.count(entry)) return false;
    // (a function that calls one that needs its neighbours needs them too: no recursion in a shader, so this ends)
    for (bool more = true; more;) {
        more = false;
        for (auto& [id, fn] : functions)
            if (!fn.needs)
                for (const uint32_t c : fn.calls)
                    if (!functions.count(c) || functions[c].needs) {
                        fn.needs = more = true;
                        break;
                    }
    }
    const Function& body = functions[entry];
    std::unordered_map<uint32_t, size_t> at;
    for (size_t b = 0; b < body.blocks.size(); b++) at[body.blocks[b].label] = b;
    const auto calls_need = [&](uint32_t id) {
        const auto it = functions.find(id);
        return it == functions.end() || it->second.needs;
    };
    const auto asks = [&](size_t from, size_t to) {   // (an instruction in these words needs the neighbours)
        for (size_t i = from; i < to; i += code[i] >> 16) {
            const uint32_t op = code[i] & 0xffff;
            if (needs_neighbours(op) || (op == 57 && calls_need(code[i + 3]))) return true;
        }
        return false;
    };
    // (the blocks that can run after block b, b itself only where a loop comes back to it; `stop` and `stop2` not entered)
    const auto after = [&](std::vector<uint32_t> open, uint32_t stop, uint32_t stop2) {
        std::unordered_set<size_t> seen;
        while (!open.empty()) {
            const uint32_t label = open.back();
            open.pop_back();
            const auto it = at.find(label);
            if (it == at.end() || label == stop || label == stop2 || !seen.insert(it->second).second) continue;
            for (const uint32_t t : body.blocks[it->second].to) open.push_back(t);
        }
        return seen;
    };
    std::vector<uint8_t> asking(body.blocks.size()), going_on(body.blocks.size());
    for (size_t b = 0; b < body.blocks.size(); b++) {
        const Block& k = body.blocks[b];
        asking[b] = asks(k.begin, k.end);
        // (a loop's continue part has to reach the loop's head again: nothing in it may end)
        if (k.loop_merge)
            for (const size_t c : after({code[k.loop_merge + 2]}, k.label, code[k.loop_merge + 1])) going_on[c] = 1;
    }
    std::unordered_set<size_t> ends;                   // (the demotes that become OpKill)
    std::unordered_map<uint32_t, uint32_t> last_label;   // (a cut block's label: that of the part its branch is in now)
    uint32_t bound = code[3];
    for (size_t b = 0; b < body.blocks.size(); b++) {
        const Block& k = body.blocks[b];
        if (k.demotes.empty() || k.loop_merge || going_on[b]) continue;
        bool later = false;
        for (const size_t c : after(k.to, 0, 0)) later |= asking[c] != 0;
        if (later) continue;
        for (const size_t d : k.demotes)
            if (!asks(d, k.end)) ends.insert(d), last_label[k.label] = 0;
    }
    if (count) count->ended = (uint32_t)ends.size();
    if (ends.empty()) return false;
    out->clear();
    out->reserve(n + ends.size() * 2);
    out->insert(out->end(), code, code + 5);
    uint32_t label = 0;
    std::vector<size_t> phis;
    for (size_t i = 5; i < n;) {
        const uint32_t op = code[i] & 0xffff, words = code[i] >> 16;
        if (op == kLabel) label = code[i + 1];
        if (op == 245) phis.push_back(out->size());
        if (ends.count(i)) {   // (what followed is a block nothing goes to: its values are still named by what is after it)
            out->insert(out->end(), {1u << 16 | kKill, 2u << 16 | kLabel, bound});
            last_label[label] = bound++;
        } else {
            out->insert(out->end(), code + i, code + i + words);
        }
        i += words;
    }
    for (const size_t p : phis)   // (OpPhi names the block each value comes from)
        for (uint32_t w = 4; w < (*out)[p] >> 16; w += 2)
            if (const auto it = last_label.find((*out)[p + w]); it != last_label.end()) (*out)[p + w] = it->second;
    (*out)[3] = bound;
    return true;
}

}   // namespace end_discards
