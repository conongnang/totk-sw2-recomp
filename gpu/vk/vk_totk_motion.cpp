// TotK's per-object motion. The temporal chain's motion vectors (vk_temporal.cpp, shaders/dlss_prep.comp) are the camera's: a
// character, an animal or a carried thing that moves by itself has none, and leaves a trail under an upscaler and a second outline
// in a generated frame. OoT's skinned draws have a pass of their own (actor_motion), written for that game's vertex layout; TotK's
// draws have many layouts, so here the game's own vertex shaders say where a vertex was.
//
// How: while the scene is drawn, each solid draw whose vertex shader has a motion variant (totk_motion_spirv.h) is noted with the
// bytes of the uniform blocks its position reads (totk_motion.h Frame). Where the chain has made the camera's motion, the draws
// noted are paired with the frame before's, and those that moved are drawn again into the motion image with the variant, which
// reads both frames' blocks from a buffer of ours (shaders/totk_motion.frag). The game's vertex and index buffers are read where
// they are. What has no variant or no pair keeps the camera's motion.
//
// The method is TotK Recomp's (vk_mvobj_*, runtime/vk_exec_draw.c), Copyright (c) 2026 Valiantsin Dzerakh, MIT (LICENSE-MIT).
//
// Costs, all bounded: the bytes a frame keeps (totk_motion.h kFrameBytes), the draws looked at and drawn again (kFrameShots,
// kFrameDrawn); variants and pipelines are made on the workers behind the game's own, and a draw waits for none.
//
// On where something reads the motion: an upscaler, or FSR 3.1's frame generation. RX_VK_TOTK_OBJ_MOTION=0 turns it off, =count
// notes and pairs and logs but draws nothing.
#include "vk_totk_motion.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "depth_range.h"
#include "shaders/totk_motion_frag_spv.h"
#include "totk_motion.h"
#include "vk_builtin_spv.h"
#include "vk_gprof.h"   // (RX_VK_PASS_TIMING=1: this pass's GPU time)
#include "vk_jobs.h"
#include "vk_progcache.h"
#include "vk_temporal.h"
#include "vk_texture.h"
#include "vk_work.h"   // (after the others: its commands go through the recorder in their order, and count for full_barrier)

namespace mkwvk {
namespace {

using namespace totk_motion;
constexpr uint32_t kDepthBinding = 64;   // (shaders/totk_motion.frag)

int mode() {   // 0 off, 1 on, 2 count
    static const int m = [] {
        const char* e = getenv("RX_VK_TOTK_OBJ_MOTION");
        if (!temporal_totk() || (!env_on_or("RX_VK_TOTK_OBJ_MOTION", 1) && (!e || strcmp(e, "count")))) return 0;
        if (!dev.push_descriptor || !vkCmdPushDescriptorSetKHR) {
            logf("vk: object motion: no push descriptors on this device: the camera's motion alone");
            return 0;
        }
        const int v = e && !strcmp(e, "count") ? 2 : 1;
        logf("vk: object motion: %s", v == 2 ? "TotK's moving draws are counted, none drawn again (RX_VK_TOTK_OBJ_MOTION=count)"
                                             : "TotK's moving draws give their own motion (RX_VK_TOTK_OBJ_MOTION)");
        return v;
    }();
    return m;
}

/// A vertex shader's variant, by its program (and variant of it). Made once; never freed
struct Shape {
    enum State : int { Building, Ready, None };
    std::atomic<int> state{Building};
    VkShaderModule module = VK_NULL_HANDLE;
    VkDescriptorSetLayout set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    uint32_t banks = 0, inputs = 0;
    uint32_t used[kBanks]{};            // (how much of each bank the game's shader reads)
    std::vector<uint8_t> c1;            // (its constants: bank 1)
    uint64_t retry_at = 0;              // (its SPIR-V was not to be had: asked again at that frame)
    int tries = 0;
};
struct Pipe {
    std::atomic<bool> done{false};
    VkPipeline pipeline = VK_NULL_HANDLE;
};

/// What a noted draw needs to be drawn again, beside its Shot
struct Again {
    const Texture* depth = nullptr;
    Shape* shape = nullptr;
    Pipe* pipe = nullptr;
    uint64_t program = 0;
    uint64_t ibuf = 0;
    int itype = 0, count = 0, base_vertex = 0, base_instance = 0, instances = 1;
    struct { uint64_t addr, size; uint32_t stride; } stream[15]{};
    uint32_t streams = 0;   // (the ones the variant reads, a bit each)
    VkPrimitiveTopology topology{};
    bool restart = false;
    VkCullModeFlags cull = 0;
    VkFrontFace front{};
    float near_z = 0, far_z = 1;
};

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation memory = nullptr;
    void* map = nullptr;
    uint64_t size = 0;
};

struct Counts {
    uint64_t frames = 0, noted = 0, still = 0, fresh = 0, other = 0, drawn = 0, waiting = 0, unbound = 0, left_out = 0, no_attribute = 0;
    uint64_t bytes = 0, ns_note = 0, ns_draw = 0;
};

struct State {
    std::mutex mu;
    std::atomic<uint64_t> solid{0}, flat{0};   // (totk_motion_seen's since the last line)
    std::unordered_map<uint64_t, std::unique_ptr<Shape>> shapes;
    std::unordered_map<uint64_t, std::unique_ptr<Pipe>> pipes;
    std::map<uint32_t, std::pair<VkDescriptorSetLayout, VkPipelineLayout>> layouts;   // by the banks
    std::map<std::string, int> refused;
    int variants = 0, pipelines = 0;
    Frame frame[2];
    std::vector<Again> again;   // (this frame's, of the shots not known to stand still: Shot::more)
    uint64_t notes = 0;         // (draws noted so far, for Clock)
    int at = 0;                 // (this frame's)
    bool taken = false;         // (this frame's draws were drawn: what follows is after the engine)
    std::chrono::steady_clock::time_point taken_at{};
    Buffer ring[6];             // (one in use stays so for a few frames, as vk_temporal.cpp's uploads)
    int ring_at = 0;
    Counts n;
};
State& st() {
    static State* s = new State;
    return *s;
}

uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ h >> 29;
}

/// The set and pipeline layouts for the banks a variant reads (the lock held)
bool layouts_for(State& s, uint32_t banks, VkDescriptorSetLayout& set, VkPipelineLayout& layout) {
    if (const auto it = s.layouts.find(banks); it != s.layouts.end()) {
        set = it->second.first, layout = it->second.second;
        return true;
    }
    std::vector<VkDescriptorSetLayoutBinding> b;
    for (uint32_t k = 0; k < kBanks; k++) {
        if (!(banks >> k & 1)) continue;
        b.push_back({k, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr});
        if (kMovingBanks >> k & 1) b.push_back({kThenBinding + k, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr});
    }
    b.push_back({kDepthBinding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    if (b.size() > dev.max_push_descriptors) return false;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    li.bindingCount = (uint32_t)b.size(), li.pBindings = b.data();
    if (vkCreateDescriptorSetLayout(dev.device, &li, nullptr, &set) != VK_SUCCESS) return false;
    const VkPushConstantRange pr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16};
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1, pi.pSetLayouts = &set, pi.pushConstantRangeCount = 1, pi.pPushConstantRanges = &pr;
    if (vkCreatePipelineLayout(dev.device, &pi, nullptr, &layout) != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(dev.device, set, nullptr);
        return false;
    }
    s.layouts[banks] = {set, layout};
    return true;
}

/// On a worker: the variant of a program's vertex stage. program: a copy, the renderer's may be gone by now
void make_shape(Shape& shape, const Program& program, size_t stage) {
    std::vector<uint32_t> code;
    State& s = st();
    if (!program_cache_stage_code(program, stage, code)) {   // (translated just now and not saved yet: asked again, a few times)
        std::lock_guard lk(s.mu);
        if (++shape.tries < 5) {
            shape.retry_at = texture_frame_no() + 120;
            return;
        }
        s.refused["its SPIR-V is not kept"]++;
        shape.state.store(Shape::None, std::memory_order_release);
        return;
    }
    const Variant v = make_variant(code);
    const char* why = v.why;
    VkShaderModule module = VK_NULL_HANDLE;
    if (!v.spirv.empty()) {
        if (!(v.banks & kMovingBanks & ~(1u << kCamera))) why = "the camera alone";
        else if (v.banks & (1u << 0 | 1u << 2)) why = "a driver bank";   // (c0, c2: not blocks of the game's)
        else if (!(module = make_module(v.spirv, program.key))) why = "no shader module";
    }
    std::lock_guard lk(s.mu);
    if (module && layouts_for(s, v.banks, shape.set, shape.layout)) {
        shape.module = module, shape.banks = v.banks, shape.inputs = v.inputs;
        s.variants++;
        shape.state.store(Shape::Ready, std::memory_order_release);
        return;
    }
    if (module) vkDestroyShaderModule(dev.device, module, nullptr), why = "too many blocks";
    s.refused[why]++;
    shape.state.store(Shape::None, std::memory_order_release);
}

/// The program's shape (the lock held), its variant asked for at the first call
Shape& shape_of(State& s, const Program& p) {
    std::unique_ptr<Shape>& e = s.shapes[mix(p.key, p.variant)];
    const bool first = !e;
    if (first) e = std::make_unique<Shape>();
    Shape* shape = e.get();
    if (!first && !(shape->retry_at && texture_frame_no() >= shape->retry_at)) return *shape;
    shape->retry_at = 0;
    size_t stage = p.stages.size();
    for (size_t k = 0; k < p.stages.size(); k++)
        if (p.stages[k].vk_stage == VK_SHADER_STAGE_VERTEX_BIT) stage = k;
    // (a geometry or tessellation stage moves the vertices after the vertex stage)
    const bool plain = !p.mesh && !p.fallback && stage < p.stages.size() &&
                       std::all_of(p.stages.begin(), p.stages.end(), [](const Stage& x) {
                           return x.vk_stage == VK_SHADER_STAGE_VERTEX_BIT || x.vk_stage == VK_SHADER_STAGE_FRAGMENT_BIT;
                       });
    if (!plain) {
        shape->state.store(Shape::None, std::memory_order_release);
        return *shape;
    }
    if (first) {
        const Stage& v = p.stages[stage];
        for (uint32_t k = 0; k < kBanks && k < Shader::Info::MAX_CBUFS; k++) shape->used[k] = v.info.constant_buffer_used_sizes[k];
        shape->c1 = v.c1;
        shape->c1.resize(std::max<size_t>((shape->c1.size() + 15) & ~(size_t)15, 16), 0);
    }
    auto copy = std::make_shared<Program>();
    copy->key = p.key, copy->variant = p.variant, copy->stages = p.stages;
    jobs_push_late([shape, copy, stage] { make_shape(*shape, *copy, stage); }, nullptr,
                   [shape]() noexcept { shape->state.store(Shape::None, std::memory_order_release); });
    return *shape;
}

struct PipeWant {
    VkShaderModule module;
    VkPipelineLayout layout;
    VkPrimitiveTopology topology;   // (its class; the draw's own is dynamic)
    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    std::vector<VkVertexInputBindingDivisorDescriptionEXT> divisors;
};
/// On a worker
void make_pipe(Pipe& pipe, const PipeWant& w) {
    static const VkShaderModule frag = [] {
        const auto f = BUILTIN_SPV(TOTK_MOTION_FRAG_SPV);
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize = f.size, mi.pCode = f.code;
        VkShaderModule m = VK_NULL_HANDLE;
        IntelDriverGate gate;
        return extern_guarded_shader_module(&mi, &m) == VK_SUCCESS ? m : VK_NULL_HANDLE;
    }();
    VkPipeline made = VK_NULL_HANDLE;
    if (frag) {
        VkPipelineShaderStageCreateInfo stages[2]{{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                  {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT, stages[0].module = w.module, stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, stages[1].module = frag, stages[1].pName = "main";
        VkPipelineVertexInputDivisorStateCreateInfoEXT vd{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_DIVISOR_STATE_CREATE_INFO_EXT};
        vd.vertexBindingDivisorCount = (uint32_t)w.divisors.size(), vd.pVertexBindingDivisors = w.divisors.data();
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        if (!w.divisors.empty()) vi.pNext = &vd;
        vi.vertexBindingDescriptionCount = (uint32_t)w.bindings.size(), vi.pVertexBindingDescriptions = w.bindings.data();
        vi.vertexAttributeDescriptionCount = (uint32_t)w.attributes.size(), vi.pVertexAttributeDescriptions = w.attributes.data();
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = w.topology;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        const depth_range::ClipControl clip(dev.native_depth, host->depth_minus_w() != 0);   // (the variant is the game's vertex stage)
        vp.pNext = clip.next();
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL, rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState ba{};
        ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1, cb.pAttachments = &ba;
        const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE,
                                      VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
                                      VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE, VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = (uint32_t)std::size(dyn), ds.pDynamicStates = dyn;
        const VkFormat format = VK_FORMAT_R16G16_SFLOAT;
        VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        ri.colorAttachmentCount = 1, ri.pColorAttachmentFormats = &format;
        VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gi.pNext = &ri;
        gi.stageCount = 2, gi.pStages = stages;
        gi.pVertexInputState = &vi, gi.pInputAssemblyState = &ia, gi.pViewportState = &vp, gi.pRasterizationState = &rs;
        gi.pMultisampleState = &ms, gi.pColorBlendState = &cb, gi.pDynamicState = &ds, gi.layout = w.layout;
        IntelDriverGate gate;
        if (extern_guarded_graphics(VK_NULL_HANDLE, &gi, &made) != VK_SUCCESS) made = VK_NULL_HANDLE;
    }
    pipe.pipeline = made;
    pipe.done.store(true, std::memory_order_release);
    State& s = st();
    std::lock_guard lk(s.mu);
    if (made) s.pipelines++;
    else s.refused["no pipeline"]++;
}

/// The topology that stands for t's class in a pipeline made with the topology dynamic
VkPrimitiveTopology class_of(VkPrimitiveTopology t) {
    switch (t) {
    case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST:
    case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:
    case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    default: return VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    }
}

/// RX_VK_TOTK_OBJ_MOTION_TRACE=<frames>: every that many frames, one frame's noted draws, a line each
void trace(const State& s, const Frame& now, const Frame& then, const std::vector<Pair>& pairs) {
    static const int every = getenv("RX_VK_TOTK_OBJ_MOTION_TRACE") ? atoi(getenv("RX_VK_TOTK_OBJ_MOTION_TRACE")) : 0;
    if (every <= 0 || now.no % (uint64_t)every) return;
    static const char* const word[] = {"moved", "still", "new", "other"};
    for (size_t i = 0; i < now.shots.size() && i < 600; i++) {
        const Shot& x = now.shots[i];
        if (x.more < 0) continue;   // (it stands still)
        const Again& a = s.again[(size_t)x.more];
        char changed[96];
        int n = 0;
        changed[0] = 0;
        const float* was = pairs[i].then >= 0 ? then.shots[(size_t)pairs[i].then].place.place : x.place.place;
        if (pairs[i].then >= 0)
            for (uint32_t b = 0; b < kBanks && n < 80; b++) {
                const Block &p = x.block[b], &q = then.shots[(size_t)pairs[i].then].block[b];
                if (!p.size || !q.size) continue;   // (what a draw that stood still did not keep)
                if ((x.banks >> b & 1) && b != 1 && (p.size != q.size || std::memcmp(now.data(p), then.data(q), p.size)))
                    n += snprintf(changed + n, sizeof changed - (size_t)n, " c%u", b);
            }
        logf("vk: object motion: f%llu %s prog %016llx banks %05x n%d inst%d c5 %u c7 %u bytes place %.2f %.2f %.2f by %.3f %.3f %.3f changed%s%s",
             (unsigned long long)now.no, word[(int)pairs[i].found], (unsigned long long)a.program, x.banks, a.count, a.instances,
             x.block[kBones].size, x.block[kPlace].size, x.place.place[0], x.place.place[1], x.place.place[2],
             x.place.place[0] - was[0], x.place.place[1] - was[1], x.place.place[2] - was[2], n ? changed : " nothing",
             a.pipe->done.load(std::memory_order_acquire) ? "" : " (its pipeline is not made yet)");
    }
}

/// Every 600 frames with draws in them: what they came to (the lock held)
void report(State& s) {
    if (s.n.frames < 600) return;
    const double f = (double)s.n.frames;
    std::string none;
    for (const auto& [why, n] : s.refused) none += (none.empty() ? "" : ", ") + why + " " + std::to_string(n);
    logf("vk: object motion: a frame: %.1f draws that write the scene depth and %.1f that do not; of the first %.1f noted (%.0f KB of blocks), %.1f still, %.1f new, %.1f another object's, %.1f drawn again, "
         "%.1f waiting for a pipeline, %.1f without their buffers, %.1f left out for room, %.1f without an attribute; "
         "%.3f ms noting, %.3f ms drawing; %d variants (none for: %s), %d pipelines",
         s.solid.exchange(0) / f, s.flat.exchange(0) / f, s.n.noted / f, s.n.bytes / f / 1024, s.n.still / f, s.n.fresh / f, s.n.other / f, s.n.drawn / f, s.n.waiting / f,
         s.n.unbound / f, s.n.left_out / f, s.n.no_attribute / f, s.n.ns_note / f / 1e6, s.n.ns_draw / f / 1e6, s.variants,
         none.empty() ? "nothing" : none.c_str(), s.pipelines);
    s.n = {};
}

/// The time to its end, added to ns: every time (of 1), or one time of `of`, that one counted for them all
struct Clock {
    uint64_t& ns;
    uint32_t of = 1;   // (0: not this time)
    std::chrono::steady_clock::time_point t0 = of ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    ~Clock() { if (of) ns += (uint64_t)(std::chrono::steady_clock::now() - t0).count() * of; }
};
constexpr uint32_t kTimed = 16;   // (thousands of draws a frame: reading the clock twice for each was a tenth of the noting)

}   // namespace

bool totk_motion_on() { return mode() != 0; }

void totk_motion_seen(bool solid) { (solid ? st().solid : st().flat).fetch_add(1, std::memory_order_relaxed); }

void* totk_motion_wants(const Program& p, uint32_t* inputs) {
    State& s = st();
    std::lock_guard lk(s.mu);
    Shape& shape = shape_of(s, p);   // (it stays where it is: only its owner's pointer is in the map)
    if (shape.state.load(std::memory_order_acquire) != Shape::Ready) return nullptr;
    *inputs = shape.inputs;
    return &shape;
}

/// What the pipeline of a draw's variant is made from, for a draw whose pipeline is not asked for yet
static PipeWant pipe_want(const NvnState& s, const TotkMotionDraw& m, const Shape& shape, uint32_t streams) {
    PipeWant want{shape.module, shape.layout, class_of(m.topology), {}, {}, {}};
    for (uint32_t i = 0; i < 16; i++) {
        if (!(shape.inputs >> i & 1)) continue;
        const nvn_va_st at = *reinterpret_cast<const nvn_va_st*>(&s.vattr[i]);
        want.attributes.push_back({i, at.stream, vertex_format_taken(m.attribute[i]), (uint32_t)(at.offset & 0x3FFF)});
    }
    for (uint32_t b = 0; b < 15; b++) {
        if (!(streams >> b & 1)) continue;
        const uint32_t divisor = s.vstream[b].divisor;
        want.bindings.push_back({b, s.vstream[b].stride, divisor ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX});
        if (divisor > 1 && dev.vertex_divisor) want.divisors.push_back({b, std::min(divisor, dev.max_vertex_divisor)});
    }
    return want;
}

void totk_motion_note(const NvnState& s, const Program& p, const DrawArgs& d, const TotkMotionDraw& m, void* wants) {
    State& t = st();
    std::lock_guard lk(t.mu);
    const Clock clock{t.n.ns_note, t.notes++ % kTimed ? 0 : kTimed};
    const uint64_t frame = texture_frame_no();
    if (t.frame[t.at].no != frame) {   // (a new frame; the last, if nothing took it, is the frame before)
        t.at ^= 1;
        t.frame[t.at].begin(frame);
        t.again.clear();
        t.taken = false;
    }
    if (t.taken) return;   // (drawn after the engine: not in the motion this frame)
    Frame& f = t.frame[t.at];
    Shape& shape = *static_cast<Shape*>(wants);
    if (class_of(m.topology) == VK_PRIMITIVE_TOPOLOGY_MAX_ENUM) return;
    if (f.shots.size() >= kFrameShots) {
        f.left_out++;
        return;
    }
    uint32_t streams = 0;
    for (uint32_t left = shape.inputs & 0xffff; left; left &= left - 1) {
        const uint32_t i = (uint32_t)__builtin_ctz(left);
        const nvn_va_st at = *reinterpret_cast<const nvn_va_st*>(&s.vattr[i]);
        if (m.attribute[i] == VK_FORMAT_UNDEFINED || at.stream >= 15 || !s.vbuf[at.stream].address) {
            t.n.no_attribute++;
            return;
        }
        streams |= 1u << at.stream;
    }
    Shot x;
    x.banks = shape.banks;
    const uint64_t stamp = ub_generation();
    // The blocks of `banks` that the variant reads, kept in x. false: one is not bound or has no room, the draw is left out
    const auto keep = [&](uint32_t banks) {
        for (uint32_t left = shape.banks & banks; left; left &= left - 1) {
            const uint32_t b = (uint32_t)__builtin_ctz(left);
            if (b == 1) {   // (the shader's own constants)
                const std::vector<uint8_t>& c1 = shape.c1;   // (as long as a block is bound: shape_of)
                x.block[b] = f.keep((uint64_t)(uintptr_t)&shape, (uint32_t)c1.size(), 0, [&](uint8_t* to) { return std::memcpy(to, c1.data(), c1.size()), true; });
            } else {   // (as vk_draw.cpp uniform_range binds it)
                const nvn_p_bind_buf& u = s.ubo[0][b - 3];
                if (!u.addr) return false;
                const uint64_t reads = shape.used[b] ? std::max<uint64_t>(shape.used[b], 16) : std::max<uint64_t>(u.size, 16);
                const uint32_t n = (uint32_t)std::min<uint64_t>({reads, u.size ? std::max<uint64_t>(u.size, 16) : reads, kBlockBytes,
                                                                dev.props.limits.maxUniformBufferRange});
                x.block[b] = f.keep(u.addr, n, stamp, [&](uint8_t* to) { return ub_read(u.addr, to, n); });
            }
            if (!x.block[b].size) return f.left_out++, false;
        }
        return true;
    };
    // (what moves with it, and the camera: the next frame reads those as this one had them, should it move then)
    if (!keep(kMovingBanks)) return;
    // (the camera's block is not in the identity, nor any block's address: the game may write them elsewhere each frame)
    x.model = mix(mix(mix(mix(mix(0, p.key), d.ibuf), (uint64_t)(uint32_t)d.count << 32 | (uint32_t)d.base_vertex), (uint64_t)(uint32_t)d.instances),
                  streams ? s.vbuf[(uint32_t)__builtin_ctz(streams)].address : 0);
    // Most draws stand still, and are done here: they are not drawn again, so what that needs is not put together
    const Frame& then = t.frame[t.at ^ 1];
    x.still = still_in(f, x, then);
    if (x.still >= 0) {
        std::memcpy(x.place.place, then.shots[(size_t)x.still].place.place, sizeof x.place.place);   // (the same bytes: the same place)
        f.add(x);
        return;
    }
    if (!keep(~kMovingBanks)) return;
    const Block &c7 = x.block[kPlace], &c5 = x.block[kBones];
    place_of_blocks(c7.size ? f.data(c7) : nullptr, c7.size, c5.size ? f.data(c5) : nullptr, c5.size, x.place.place);

    x.more = (int)t.again.size();
    Again& a = t.again.emplace_back();
    a.streams = streams;
    // (most draws' pipeline is there already: what it is made from is put together only when it is not, pipe_want)
    uint64_t key = mix(mix(0, (uint64_t)(uintptr_t)&shape), class_of(m.topology));
    for (uint32_t i = 0; i < 16; i++) {
        if (!(shape.inputs >> i & 1)) continue;
        const nvn_va_st at = *reinterpret_cast<const nvn_va_st*>(&s.vattr[i]);
        key = mix(mix(key, (uint64_t)i << 32 | (uint32_t)m.attribute[i]), (uint64_t)at.stream << 32 | (at.offset & 0x3FFF));
    }
    for (uint32_t b = 0; b < 15; b++) {
        if (!(streams >> b & 1)) continue;
        const uint32_t divisor = s.vstream[b].divisor;
        key = mix(key, (uint64_t)b << 32 | divisor);
        a.stream[b] = {s.vbuf[b].address, s.vbuf[b].size, s.vstream[b].stride};
    }
    std::unique_ptr<Pipe>& pipe = t.pipes[key];
    if (!pipe) {
        pipe = std::make_unique<Pipe>();
        if (mode() == 2) pipe->done.store(true, std::memory_order_release);   // (counting: none made)
        else jobs_push_late([to = pipe.get(), want = pipe_want(s, m, shape, streams)] { make_pipe(*to, want); }, nullptr,
                            [to = pipe.get()]() noexcept { to->done.store(true, std::memory_order_release); });
    }
    a.depth = m.depth, a.shape = &shape, a.pipe = pipe.get(), a.program = p.key;
    a.ibuf = d.ibuf, a.itype = d.itype, a.count = d.count, a.base_vertex = d.base_vertex, a.base_instance = d.base_instance;
    a.instances = std::max(1, d.instances);
    a.topology = m.topology, a.restart = m.restart, a.cull = m.cull, a.front = m.front, a.near_z = m.near_z, a.far_z = m.far_z;
    f.add(x);
}

int totk_motion_draw(VkCommandBuffer cmd, const Texture* depth, VkImageView view, VkImageLayout layout, VkSampler point,
                     VkImageView motion, uint32_t w, uint32_t h, const float jitter[2], bool history, uint64_t last) {
    if (!mode()) return 0;
    State& t = st();
    std::lock_guard lk(t.mu);
    const Clock clock{t.n.ns_draw};
    Frame& now = t.frame[t.at];
    const Frame& then = t.frame[t.at ^ 1];
    if (now.no != texture_frame_no()) return t.n.frames++, report(t), 0;   // (nothing noted this frame)
    if (t.taken) return 0;
    t.taken = true;
    // (how far a thing may have gone: as actor_motion's, 60 units a second over the time since the last frame, that taken as 1/60 s
    // at the least and 1/30 s at the most. TotK's unit is a metre: Link falls at under 60 a second)
    const auto clock_now = std::chrono::steady_clock::now();
    const double between = std::chrono::duration<double>(clock_now - t.taken_at).count();
    t.taken_at = clock_now;
    const float reach = 60.0f * (float)std::clamp(between, 1.0 / 60.0, 1.0 / 30.0);
    t.n.frames++, t.n.noted += now.shots.size(), t.n.bytes += now.bytes.size(), t.n.left_out += now.left_out;
    if (now.shots.empty() || !history || !last || then.no != last) return report(t), 0;
    const std::vector<Pair> pairs = pair_frames(now, then, reach);
    trace(t, now, then, pairs);

    struct Ready {
        size_t i;
        BufferRef index, stream[15];
    };
    std::vector<Ready> draws;
    for (size_t i = 0; i < pairs.size(); i++) {
        switch (pairs[i].found) {
        case Found::Still: t.n.still++; continue;
        case Found::New: t.n.fresh++; continue;
        case Found::Other: t.n.other++; continue;
        case Found::Moved: break;
        }
        const Again& a = t.again[(size_t)now.shots[i].more];
        if (a.depth != depth) continue;
        if (draws.size() >= kFrameDrawn) {
            t.n.left_out++;
            continue;
        }
        if (mode() == 2) continue;
        if (!a.pipe->done.load(std::memory_order_acquire) || !a.pipe->pipeline) {
            t.n.waiting++;
            continue;
        }
        Ready r{i, gpu_buffer_bind(a.ibuf, (uint64_t)a.count << a.itype, false), {}};
        bool whole = (bool)r.index;
        for (uint32_t b = 0; b < 15 && whole; b++)
            if (a.streams >> b & 1) whole = (bool)(r.stream[b] = gpu_buffer_bind(a.stream[b].addr, std::max<uint64_t>(a.stream[b].size, 1), false));
        if (whole) draws.push_back(r);
        else t.n.unbound++;
    }
    if (draws.empty()) return report(t), 0;

    // both frames' blocks of those draws, each once, into this frame's buffer
    std::unordered_map<uint64_t, uint64_t> placed;   // (block << 1 | the frame before's -> its offset)
    std::vector<std::pair<const uint8_t*, Block>> copies;
    uint64_t bytes = 0;
    const auto place = [&](const Frame& f, const Block& b, uint64_t before) {
        const auto [it, fresh] = placed.try_emplace((uint64_t)b.at << 1 | before, bytes);
        if (fresh) copies.push_back({f.data(b), {(uint32_t)bytes, b.size}}), bytes = (bytes + b.size + kAlign - 1) & ~(uint64_t)(kAlign - 1);
        return it->second;
    };
    std::vector<VkDescriptorBufferInfo> infos;   // (by draw, bank order: this frame's, then the frame before's of a moving bank)
    for (const Ready& r : draws) {
        const Shot &x = now.shots[r.i], &y = then.shots[(size_t)pairs[r.i].then];
        for (uint32_t b = 0; b < kBanks; b++) {
            if (!(x.banks >> b & 1)) continue;
            infos.push_back({VK_NULL_HANDLE, place(now, x.block[b], 0), x.block[b].size});
            if (kMovingBanks >> b & 1) infos.push_back({VK_NULL_HANDLE, place(then, y.block[b], 1), y.block[b].size});
        }
    }
    Buffer& u = t.ring[t.ring_at];
    t.ring_at = (t.ring_at + 1) % (int)std::size(t.ring);
    if (u.size < bytes) {
        if (u.buffer) temporal_later([gone = u] { destroy_buffer(gone.buffer, gone.memory); });
        u = {};
        const uint64_t size = (bytes + bytes / 2 + 0xffff) & ~0xffffull;
        if (!create_buffer_cached(size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, u.buffer, u.memory, &u.map)) return u = {}, report(t), 0;
        u.size = size;
    }
    for (const auto& [from, b] : copies) std::memcpy((uint8_t*)u.map + b.at, from, b.size);
    flush_mapped(u.memory, bytes);
    for (VkDescriptorBufferInfo& i : infos) i.buffer = u.buffer;

    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = motion, ca.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {w, h}}, ri.layerCount = 1, ri.colorAttachmentCount = 1, ri.pColorAttachments = &ca;
    GprofSpan gp(cmd, "totk_motion");
    gp.items = (int)draws.size();
    vkCmdBeginRendering(cmd, &ri);
    const VkRect2D scissor{{0, 0}, {w, h}};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    const float push[4] = {(float)w, (float)h, jitter[0], jitter[1]};
    const VkDescriptorImageInfo di{point, view, layout};
    size_t info = 0;
    VkPipeline bound = VK_NULL_HANDLE;
    for (const Ready& r : draws) {
        const Again& a = t.again[(size_t)now.shots[r.i].more];
        if (bound != a.pipe->pipeline) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = a.pipe->pipeline);
        // (upside down as the game's draws are, vk_draw.cpp dynamic_state; and moved by the jitter, which the scene was drawn with
        // and the blocks as the game wrote them do not have)
        const VkViewport viewport{jitter[0] * 0.5f * (float)w, (float)h - jitter[1] * 0.5f * (float)h, (float)w, -(float)h, a.near_z, a.far_z};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetCullMode(cmd, a.cull);
        vkCmdSetFrontFace(cmd, a.front);
        vkCmdSetPrimitiveTopology(cmd, a.topology);
        vkCmdSetPrimitiveRestartEnable(cmd, a.restart);
        for (uint32_t b = 0; b < 15; b++)
            if (a.streams >> b & 1) {
                const VkDeviceSize offset = r.stream[b].offset, size = a.stream[b].size ? a.stream[b].size : VK_WHOLE_SIZE, stride = a.stream[b].stride;
                vkCmdBindVertexBuffers2(cmd, b, 1, &r.stream[b].buffer, &offset, &size, &stride);
            }
        vkCmdBindIndexBuffer(cmd, r.index.buffer, r.index.offset,
                             a.itype == 0 ? VK_INDEX_TYPE_UINT8_EXT : a.itype == 1 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
        VkWriteDescriptorSet writes[2 * kBanks + 1];
        uint32_t n = 0;
        const auto write = [&](uint32_t binding, VkDescriptorType type) -> VkWriteDescriptorSet& {
            VkWriteDescriptorSet& x = writes[n++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            x.dstBinding = binding, x.descriptorCount = 1, x.descriptorType = type;
            return x;
        };
        for (uint32_t b = 0; b < kBanks; b++) {
            if (!(a.shape->banks >> b & 1)) continue;
            write(b, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &infos[info++];
            if (kMovingBanks >> b & 1) write(kThenBinding + b, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &infos[info++];
        }
        write(kDepthBinding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &di;
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, a.shape->layout, 0, n, writes);
        vkCmdPushConstants(cmd, a.shape->layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, push);
        vkCmdDrawIndexed(cmd, (uint32_t)a.count, (uint32_t)a.instances, 0, a.base_vertex, (uint32_t)a.base_instance);
    }
    vkCmdEndRendering(cmd);
    draw_state_disturbed();   // (this bound a graphics pipeline, streams and dynamic state: the game's next draw sets its own again)
    t.n.drawn += draws.size();
    report(t);
    return (int)draws.size();
}

void totk_motion_drop() {
    if (!mode()) return;
    State& t = st();
    std::lock_guard lk(t.mu);
    for (Buffer& u : t.ring)
        if (u.buffer) {
            temporal_later([gone = u] { destroy_buffer(gone.buffer, gone.memory); });
            u = {};
        }
    for (Frame& f : t.frame) f = Frame{};
    t.again.clear();
}

}   // namespace mkwvk
