// RX_VK_DRAW_AHEAD (gpu/vk/ahead_draw.h): the packet logic itself, cut by tests/test_draw_ahead.py, on stand-ins for the slots, the
// textures and the buffers. What the helper is taught is dropped once its slot was registered anew; a packet is refused when anything
// it was read against moved; the draw after a packet that was not drawn gets that one's textures and its own descriptors whole; the
// ring goes round. From Longshot d44ed8e69 (gpu/vk/tests/descriptors/draw_ahead.cpp); "(TotK NS2E)": this fork's cases.
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "vk_state.h"
#include "vk_internal.h"
#include "vk_shader.h"
#include "vk_texture.h"
#include "tex_desc_memo.h"
#include "storage_range.h"
#include "ahead_core.h"

using VkFormat = int;
using VkDeviceSize = uint64_t;
using VkPipelineLayout = uint64_t;
using VkCommandBuffer = uint64_t;
constexpr uint64_t VK_WHOLE_SIZE = ~0ull;
struct VkDescriptorBufferInfo { VkBuffer buffer; VkDeviceSize offset, range; };
enum { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET = 35, VK_PIPELINE_BIND_POINT_GRAPHICS = 0 };
enum VkDescriptorType { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER = 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER = 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER = 7 };
struct VkWriteDescriptorSet {
    int sType;
    uint32_t dstBinding, descriptorCount;
    VkDescriptorType descriptorType;
    const VkDescriptorImageInfo* pImageInfo;
    const VkDescriptorBufferInfo* pBufferInfo;
};
static std::vector<uint32_t> pushed_bindings;
static std::vector<VkBuffer> pushed_buffers;   // (each uniform or storage write's)
static std::vector<VkDeviceSize> pushed_offsets;
static void vkCmdPushDescriptorSetKHR(VkCommandBuffer, int, VkPipelineLayout, uint32_t, uint32_t n, const VkWriteDescriptorSet* w) {
    pushed_bindings.clear(), pushed_buffers.clear(), pushed_offsets.clear();
    for (uint32_t i = 0; i < n; i++) {
        pushed_bindings.push_back(w[i].dstBinding);
        if (w[i].descriptorType != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER) pushed_buffers.push_back(w[i].pBufferInfo->buffer), pushed_offsets.push_back(w[i].pBufferInfo->offset);
    }
}

namespace mkwvk {
namespace totk_taa { constexpr uint32_t kCameraBinding = 1; }
struct PipeEntry {};
struct Program { VkPipelineLayout layout = 1; uint64_t key = 0, variant = 0; std::atomic<bool> samples_twin{false}; };
struct DescWriter { std::vector<VkWriteDescriptorSet> writes; };
static void logf(const char*, ...) {}
struct Targets { Texture* depth = nullptr; int n = 0; };
struct nvn_tex { struct { int format = 0, samples = 0, target = 0; } d; uint64_t gpu = 0; };
struct nvn_view {
    bool set_levels = false, set_layers = false, set_format = false, set_target = false, set_swizzle = false;
    int base_level = 0, nlevels = 0, target = 0, min_layer = 0, nlayers = 0, format = 0, swz[4]{};
};
struct nvn_p_set_rt { int n = 0; const nvn_tex* color[8]{}; const nvn_tex* depth = nullptr; bool has_cview[8]{}, has_dview = false; nvn_view cview[8]{}, dview; };
struct AheadReads { int n = 0; bool over = false; struct { uint64_t at; uint32_t n; } r[16]; };
static void ahead_pause() {}
namespace program_hooks { struct Table { uint64_t generation = 0; }; }

// the game's side, as the helper and the render thread see it
static program_hooks::Table hooks;
static const program_hooks::Table* program_hooks_now() { return &hooks; }
static uint64_t reg_gen = 1, samp_gen = 1, destroy_gen = 1, pack_gen = 1;
static uint32_t epoch = 1;
static std::atomic<uint64_t> ahead_ident{1};
static struct { nvn_tex t; uint32_t ver = 0; } slots[16];
static bool register_while_read = false;   // (the slot registered anew between the version's look and the slot's)
static void register_slot(int id, uint64_t gpu) { slots[id].t.gpu = gpu, slots[id].ver++, reg_gen++; }
static uint32_t texture_slot_version(int id) { return slots[id].ver; }
static bool texture_of(int id, nvn_tex* t, nvn_view*, bool* has) {
    if (register_while_read) register_while_read = false, register_slot(id, 0xB000);
    *t = slots[id].t, *has = false;
    return t->gpu != 0;
}
static uint64_t registrations_generation() { return reg_gen; }
static uint64_t sampler_registrations_generation() { return samp_gen; }
static uint64_t texture_destroy_generation() { return destroy_gen; }
static uint64_t texture_pack_generation() { return pack_gen; }
static uint32_t texture_epoch() { return epoch; }
static bool texture_still_resolved(uint32_t, uint64_t, uint64_t) { return false; }
static bool depth_writes_enabled(const NvnState&, const Targets&) { return true; }
static std::vector<const Texture*> touched;
[[maybe_unused]] static bool upload_defer_ok = false;
static Texture* put_off = nullptr;   // (its upload is put off: touched, it has no image yet)
static bool texture_touch_quick(Texture* t, bool) { return t == put_off ? false : (touched.push_back(t), true); }
static Texture* texture_touch(Texture* t, bool) { return t == put_off ? nullptr : t; }
static bool ahead_pools_ready(const void* const*, const uint64_t*, int) { return true; }
static BufferRef gpu_buffer_bind(uint64_t, uint64_t, bool) { return {}; }
static uint64_t updated_at = 0, updated_n = 0;   // (what the stream's uniform updates reach)
static bool ub_active_may_overlap(uint64_t addr, uint64_t n) { return addr < updated_at + updated_n && updated_at < addr + n; }
static bool ahead_updated(uint64_t, uint64_t) { return false; }
static struct { struct { struct { uint64_t minUniformBufferOffsetAlignment = 64; } limits; } props; } dev;
// a recording's streams (vk_draw.cpp RecordingRes), over the real stream_next: a bigger one is made, or found, when the one in use is full
using VmaAllocation = uint8_t*;
struct RecordingRes {
    VkBuffer stream = 0;
    VmaAllocation stream_alloc = nullptr;
    uint8_t* mapped = nullptr;
    uint64_t used = 0, size = 0;
    struct Stream { VkBuffer buffer; VmaAllocation alloc; uint8_t* mapped; uint64_t size; };
    std::vector<Stream> streams;
    size_t si = 0;
    uint64_t before = 0;
};
static RecordingRes recording, *cur = &recording;
static std::atomic<uint64_t> stream_extra{0}, stream_grown{0};
constexpr int kStreamUse = 0;
static VkBuffer streams_made = 0x5000;
static bool create_buffer(uint64_t bytes, int, bool, VkBuffer& b, VmaAllocation& a, void** mapped, bool) {
    return b = ++streams_made, *mapped = a = static_cast<uint8_t*>(std::calloc(1, bytes)), a != nullptr;
}
static void destroy_buffer(VkBuffer, VmaAllocation a) { std::free(a); }
#include "cut/stream.inc"
/// A recording that begins in its slot's first stream, as draw_begin_recording leaves it, with `used` bytes taken
static void begin_recording(uint64_t used) {
    if (cur->streams.empty()) stream_insert(*cur, 0, 512 << 10);
    const RecordingRes::Stream& s = cur->streams[0];
    cur->si = 0, cur->stream = s.buffer, cur->stream_alloc = s.alloc, cur->mapped = s.mapped, cur->size = s.size, cur->used = used, cur->before = 0;
}
/// A copy of the range with the updates in, where one reaches it (vk_replay.cpp ub_overlay)
static uint64_t ub_overlay(uint64_t addr, uint64_t n, uint8_t* base, uint64_t (*alloc)(uint64_t n, uint64_t align), uint64_t align) {
    if (!ub_active_may_overlap(addr, n)) return UINT64_MAX;
    const uint64_t at = alloc(n, align);
    if (at != UINT64_MAX) std::memset(base + at, (int)(addr >> 20 & 0xff), n);
    return at;
}
struct Pushed { VkCommandBuffer cmd = 0; VkPipelineLayout layout = 0; size_t n = 0; };
static std::array<Pushed, 2>& pushed() { static std::array<Pushed, 2> p; return p; }
struct PipeTls { std::unordered_map<uint64_t, PipeEntry*> mine; };
static PipeTls& pipe_fast_tls() { static PipeTls t; return t; }
// (TotK NS2E) the scene's camera: the address the frame's jitter goes into, 0 with no engine running
static uint64_t jittered = 0, jittered_at = 0;   // (and where in the stream its copy lies)
constexpr VkBuffer kJittered = 0x7177;
static bool temporal_totk_camera_jitter(uint64_t addr, float clip[2]) { return clip[0] = clip[1] = 0.5f, addr && addr == jittered; }
static VkDescriptorBufferInfo uniform_range(const NvnState&, const Stage&, uint32_t index) { return {index == 3 + totk_taa::kCameraBinding ? kJittered : 0, jittered_at, 64}; }
// (TotK NS2E) a storage buffer's range: the game's pools, and what was bound
static int env_on_or(const char*, int v) { return v; }
static uint64_t pool_lo = 0, pool_hi = 0;
static uint64_t ahead_pool_end(uint64_t at) { return at >= pool_lo && at < pool_hi ? pool_hi : 0; }

namespace ah {
#include "cut/ah_types.inc"
#include "cut/ah_learn.inc"
#include "cut/ah_effects.inc"
#include "cut/ah_program_stands.inc"
#include "cut/ah_usable.inc"
static void resolve(const Special&, VkDescriptorBufferInfo&) {}
#include "cut/ah_bind_desc.inc"
#include "cut/ah_check.inc"
static uint64_t bound_at = 0, bound_n = 0;
static bool hbind(Helper&, Pkt&, uint64_t addr, uint64_t n, VkBuffer& b, uint64_t& off) {   // (as ahead_bind: only where one pool holds all of it)
    bound_at = addr, bound_n = n, b = 3, off = addr - pool_lo;
    return addr >= pool_lo && addr + n <= pool_hi;
}
/// descriptors()' storage buffers alone
static int storage(Helper& H, Pkt& k, const NvnState& s, const Op& o) {
    const uint64_t salign = 16;
    const bool snapshot = false;   // (ub_snapshot: on, every storage buffer is the render thread's)
    const VkDescriptorBufferInfo none{};
    uint32_t ni = 0;
    int why = Y_OK;
    bound_at = bound_n = 0;
#include "cut/ah_storage.inc"
    return why;
}
}   // namespace ah
#include "cut/ah_ring.inc"
}   // namespace mkwvk
using namespace mkwvk;

namespace {
int failed = 0;
void check(bool ok, const char* what) {
    if (!ok) failed++, printf("FAIL: %s\n", what);
}
Texture tex_a, tex_b;
constexpr VkImageViewType k2D = VK_IMAGE_VIEW_TYPE_2D;
void fresh() {
    for (auto& s : slots) s = {};
    tex_a = {}, tex_b = {}, tex_a.id = 1, tex_b.id = 2;
    register_while_read = false, put_off = nullptr, jittered = jittered_at = 0, updated_at = updated_n = 0;
    touched.clear(), pushed_bindings.clear(), pushed_buffers.clear(), pushed_offsets.clear();
    begin_recording(0);
    pushed() = {};
    ah::owed.clear(), ah::desc_seq = 0, ah::over_prev = 0;
    destroy_gen++, epoch++;
}
/// The render thread tells the helper that what slot `id` holds now is texture t
void teach(int id, Texture& t) {
    ah::teach({1, (uint32_t)id, (uint8_t)k2D, 0, 0, slots[id].ver, destroy_gen, (void*)0x51, (void*)(uintptr_t)(0x1000 + t.id), &t, t.id, ah::samp_pack_gen()});
}
/// The texture the helper takes for slot `id`, as descriptors() asks: by its number, then by what the slot holds
const Texture* found(ah::Helper& H, int id, const Texture** sampled = nullptr) {
    tex_desc_memo::sync_generations(*H.tex, reg_gen, H.sgen, texture_slot_version, true);
    tex_desc_memo::HitResult hr{};
    const auto look = [&] {
        return tex_desc_memo::lookup<false>(*H.tex, (uint32_t)id, k2D, false, true, 1, destroy_gen, true, (VkImageView)9, hr, texture_still_resolved,
                                            [](bool) { return (VkSampler)0; }, [](tex_desc_memo::State&, tex_desc_memo::Entry&, uint32_t, bool) { return true; }, texture_slot_version);
    };
    if (!look() && !(ah::by_content(H, (uint32_t)id, k2D, 0, destroy_gen) && look())) return nullptr;
    if (sampled) *sampled = hr.sampled_tex;
    return hr.tex;
}
std::unique_ptr<ah::Helper> helper() {
    auto H = std::make_unique<ah::Helper>();
    H->sgen = ah::samp_pack_gen();
    return H;
}

uint8_t ops[4096];
/// A prepared packet for the op at `at`: two textures' writes, `changed` of them against the packet before
ah::Pkt& prepare(int at, uint8_t changed, bool full = false) {
    const uint64_t seq = ah::sh.head.load() + 1;
    ah::Pkt& k = ah::sh.ring[seq % ah::kRing];
    std::memset(static_cast<void*>(&k), 0, sizeof k);
    k.at = ops + at, k.seq = seq, k.desc_prev = seq - 1, k.desc_ok = 1, k.vb_ok = 1, k.full = full;
    k.reg = reg_gen, k.sgen = ah::samp_pack_gen(), k.dgen = destroy_gen, k.epoch = epoch, k.stamp = ahead_ident, k.hooks = hooks.generation;
    k.n_w = 2, k.w[0] = {0, 3, 1, 0}, k.w[1] = {1, 3, 1, 1}, k.n_info = 2;
    k.n_d = changed;
    for (uint8_t i = 0; i < changed; i++) k.d[i] = {i, 3, 1, i};
    ah::sh.head.store(seq);
    return k;
}
ah::Pkt* take(int at) { return ahead_take(ops + at), ah::now; }
using Bindings = std::vector<uint32_t>;

/// A texture taught before its slot was registered anew is not kept as the new one's
void taught() {
    for (int how = 0; how < 3; how++) {
        fresh();
        auto H = helper();
        register_slot(5, 0xA000), teach(5, tex_a);
        if (how == 0) {   // (still the slot's: found by its number, and by what it is under another)
            ah::learn_drain(*H);
            check(found(*H, 5) == &tex_a, "a taught texture is found by its slot");
            register_slot(6, 0xA000);
            check(found(*H, 6) == &tex_a, "a taught texture is found by what it is under another slot");
        } else if (how == 1) {   // (registered anew before the helper hears of it)
            register_slot(5, 0xB000);
            ah::learn_drain(*H);
            check(found(*H, 5) == nullptr, "the old texture under the new registration");
            register_slot(6, 0xB000);
            check(found(*H, 6) == nullptr, "the old texture under the new registration");
            teach(5, tex_b), ah::learn_drain(*H);
            check(found(*H, 5) == &tex_b, "the new texture, once taught");
        } else {   // (registered anew while the helper reads it)
            register_while_read = true;
            ah::learn_drain(*H);
            check(!register_while_read, "the slot was read");
            check(found(*H, 5) == nullptr, "the texture of a slot registered meanwhile");
        }
    }
    // (TotK NS2E) taught before a texture pack's images came or went: not kept
    fresh();
    auto H = helper();
    register_slot(5, 0xA000), teach(5, tex_a);
    pack_gen++, H->sgen = ah::samp_pack_gen();
    ah::learn_drain(*H);
    check(found(*H, 5) == nullptr, "a texture taught before the texture pack changed");
}

/// The helper's look leaves gpu_written to the render thread
void sampled() {
    fresh();
    auto H = helper();
    register_slot(5, 0xA000), teach(5, tex_a), ah::learn_drain(*H);
    tex_a.gpu_written = true;
    const Texture* s = &tex_b;
    check(found(*H, 5, &s) == &tex_a, "the texture the GPU wrote is found");
    check(s == nullptr, "the helper does not say what the GPU wrote");
}

/// A packet is refused once anything it was read against moved
void refused() {
    static const char* const what[] = {"a mod's hooks", "a texture registration", "a sampler registration", "a texture gone", "a new submission part",
                                       "a range's buffer", "the state's bindings", "a texture pack's images", "a first use whose upload is put off", "its own depth target"};
    for (int i = 0; i < 10; i++) {
        fresh();
        ahead_reset(1);
        NvnState s{};
        Targets at;
        ah::Pkt& k = prepare(1, 2, true);
        check(take(1) == &k, "the draw's packet is taken");
        check(ah::usable(k, s, at), "a packet nothing moved under is usable");
        switch (i) {
        case 0: hooks.generation++; break;
        case 1: reg_gen++; break;
        case 2: samp_gen++; break;
        case 3: destroy_gen++; break;
        case 4: epoch++; break;
        case 5: ahead_ident++; break;
        case 6: s.bind_gen++; break;
        case 7: pack_gen++; break;
        case 8: put_off = &tex_a, k.touch[k.n_touch++] = &tex_a; break;
        case 9: at.depth = &tex_b, k.depth[k.n_depth++] = &tex_b; break;
        }
        if (ah::usable(k, s, at)) check(false, (std::string("a stale packet was taken: ") + what[i]).c_str());
        ahead_finish();
    }
}

/// (TotK NS2E) A packet's program stands in for program_for only while what picked its variant does
void program() {
    fresh();
    ahead_reset(1);
    NvnState s{};
    ah::Pkt& k = prepare(1, 2, true);
    check(ah::program_stands(k, s), "a packet's program stands");
    k.by_memory = 1;
    check(!ah::program_stands(k, s), "a program picked through memory is asked for again");
    k.by_memory = 0, reg_gen++;
    check(!ah::program_stands(k, s), "a program picked by a slot registered anew since");
    k.reg = reg_gen, s.bind_gen++;
    check(!ah::program_stands(k, s), "a program picked under other bindings");
    s.bind_gen--, hooks.generation++;
    check(!ah::program_stands(k, s), "a program picked under other hooks");
    ahead_finish();
}

/// After a packet that was not drawn, the next draw has its texture and whole descriptors
void after_a_skipped_one() {
    fresh();
    ahead_reset(1);
    const NvnState s{};
    const Targets at;
    const Program p;
    prepare(1, 2, true);
    ah::Pkt& left_out = prepare(2, 1);   // (names the first use of tex_a)
    left_out.touch[left_out.n_touch++] = &tex_a, left_out.tex[left_out.n_tex++] = &tex_a;
    ah::Pkt& third = prepare(3, 1);
    third.tex[third.n_tex++] = &tex_a;
    prepare(4, 1);
    const auto draw = [&](int op) {
        ah::Pkt* k = take(op);
        check(k && ah::usable(*k, s, at), "the draw's packet is usable");
        if (k) ah::bind_desc(1, p, *k, s);
    };
    draw(1);
    check((pushed_bindings == Bindings{0, 1}), "the first packet pushes all of its writes");
    check(touched.empty(), "no texture is touched yet");
    draw(3);   // (2 was not drawn)
    check((touched == std::vector<const Texture*>{&tex_a}), "a skipped packet's texture was not touched");
    check((pushed_bindings == Bindings{0, 1}), "changes were pushed against a packet that was not drawn");
    draw(4);   // (right after 3: the changes are enough)
    check((pushed_bindings == Bindings{0}), "only the changes are pushed after a drawn packet");
    check(touched.size() == 1, "a texture is touched once");
    ahead_finish();
}

/// (TotK NS2E) The scene's camera is bound with the frame's jitter in, at every draw while there is one, and the game's own again after
void camera() {
    fresh();
    ahead_reset(1);
    const Stage stage{};
    const Program p;
    const NvnState s{};
    const auto draw = [&](int op) {   // (write 0 is the camera, buffer 3 in the packet; nothing changed since the packet before)
        ah::Pkt& k = prepare(op, 0, op == 1);
        k.w[0] = {0, 1, 1, 0}, k.info[0].b = {3, 0, 64}, k.ubo[k.n_ubo++] = {0xCA0, 64, 0, &stage};
        k.w[1] = {1, 1, 1, 1}, k.info[1].b = {4, 0, 64}, k.ubo[k.n_ubo++] = {0xCA0, 64, 1, nullptr};   // (the same range, not as the camera)
        check(take(op) == &k, "the draw's packet is taken");
        ah::bind_desc(1, p, k, s);
    };
    draw(1);
    check((pushed_buffers == std::vector<VkBuffer>{3, 4}), "with no jitter the game's memory is bound");
    jittered = 0xCA0;
    draw(2);
    check((pushed_bindings == Bindings{0} && pushed_buffers == std::vector<VkBuffer>{kJittered}), "the camera has the frame's jitter");
    // (the same copy for the draws after it, thousands of them: it is in the set)
    pushed_bindings.clear(), pushed_buffers.clear();
    draw(3);
    check(pushed_bindings.empty(), "the camera's copy was pushed again for a draw it had not changed for");
    jittered_at = 0x400;   // (a new copy in the same stream: the block changed)
    draw(4);
    check((pushed_bindings == Bindings{0} && pushed_offsets == std::vector<VkDeviceSize>{0x400}), "a new copy of the camera is bound");
    pushed() = {};         // (another pipeline's set was pushed in between: nothing of the packets' is known to be there)
    draw(5);
    check((pushed_buffers == std::vector<VkBuffer>{kJittered, 4}), "the camera's copy is pushed into a set that lost it");
    jittered = 0;
    draw(6);
    check((pushed_buffers == std::vector<VkBuffer>{3, 4}), "the game's camera is bound again once the jitter ends");
    ahead_finish();
}

/// (TotK NS2E) The check over a draw whose recording went on in a bigger stream while its descriptors were built: a copy made before
/// that is in the stream before, which the recording keeps, and is what a packet binds too. Any other buffer is wrong
void checked() {
    constexpr uint64_t kSmall = 0x100000, kBig = 0x200000, kFull = 400 << 10;   // (two uniform buffers, 0x60 bytes and 128 KB)
    constexpr VkBuffer kPool = 3;
    const Program p;
    const NvnState s{};
    VkDescriptorBufferInfo made[2];
    DescWriter d;
    for (uint32_t i = 0; i < 2; i++) {
        VkWriteDescriptorSet w{};
        w.dstBinding = i, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w.pBufferInfo = &made[i];
        d.writes.push_back(w);
    }
    const auto uniform = [](uint64_t addr, uint64_t n) {   // (uniform_range)
        if (ub_active_may_overlap(addr, n) && stream_reserve(n, 64))
            if (const uint64_t at = ub_overlay(addr, n, cur->mapped, stream_alloc, 64); at != UINT64_MAX) return VkDescriptorBufferInfo{cur->stream, at, n};
        return VkDescriptorBufferInfo{kPool, addr, n};
    };
    const auto packet = [&](int op) -> ah::Pkt& {
        ah::Pkt& k = prepare(op, 0, true);
        k.p = &p, k.n_w = 2, k.n_info = 2;
        k.w[0] = {0, 1, 1, 0}, k.info[0].b = {kPool, kSmall, 0x60}, k.ubo[k.n_ubo++] = {kSmall, 0x60, 0, nullptr};
        k.w[1] = {1, 1, 1, 1}, k.info[1].b = {kPool, kBig, 128 << 10}, k.ubo[k.n_ubo++] = {kBig, 128 << 10, 1, nullptr};
        return k;
    };
    const auto wrong = [&](const ah::Pkt& k) {
        ah::c = {};
        ah::check(k, d, p);
        if (ah::c.chk != 1) check(false, "the packet was compared");
        return ah::c.bad_d;
    };
    fresh();
    ahead_reset(2);
    updated_at = kSmall, updated_n = kBig + (128 << 10) - kSmall;   // (both are under an update)
    begin_recording(1000);
    ah::Pkt& k = packet(1);
    made[0] = uniform(kSmall, 0x60), made[1] = uniform(kBig, 128 << 10);
    check(made[0].buffer == made[1].buffer && !wrong(k), "copies in the stream in use are right");
    begin_recording(kFull);
    const VkBuffer first = cur->stream;
    made[0] = uniform(kSmall, 0x60), made[1] = uniform(kBig, 128 << 10);
    check(made[0].buffer == first && made[1].buffer != first && made[1].buffer == cur->stream, "the second copy moved the recording to a bigger stream");
    check(!wrong(k), "a copy made before the recording's stream moved is right");
    check(ah::c.moved == 1, "the one copy left in the stream before is counted");
    // (what a taken packet binds there: the same places)
    begin_recording(kFull);
    ah::bind_desc(1, p, k, s);
    check((pushed_buffers == std::vector<VkBuffer>{made[0].buffer, made[1].buffer} && pushed_offsets == std::vector<VkDeviceSize>{made[0].offset, made[1].offset}),
          "a taken packet binds the copies where the draw does");
    // (and what is not that copy is wrong as before)
    const VkDescriptorBufferInfo right = made[0];
    made[0].buffer = 0x99;
    check(wrong(k) == 1, "a buffer of nobody's was let through");
    made[0] = right, made[0].range = 0x40;
    check(wrong(k) == 1, "a copy of another size was let through");
    made[0] = right, updated_at = kBig, updated_n = 128 << 10;
    check(wrong(k) == 1, "a copy with no update under it was let through");
    updated_at = kSmall, updated_n = kBig + (128 << 10) - kSmall;
    begin_recording(1000);   // (the slot's next recording, still in its first stream: the bigger one is not its own)
    made[0] = uniform(kSmall, 0x60), made[1] = {cur->streams[1].buffer, 0, 128 << 10};
    check(wrong(k) == 1, "a stream the recording did not reach was let through");
    // (a driver bank's bytes are compared in the stream it went into, too)
    static uint8_t bank[0x60];
    std::memset(bank, 0x11, sizeof bank);
    ah::Pkt& b = packet(2);
    b.n_ubo = 0, b.ubo[b.n_ubo++] = {kBig, 128 << 10, 1, nullptr};
    b.special[b.n_special++] = {nullptr, bank, 1, sizeof bank, (uint8_t)ah::kBank, 0, 0, 0};
    for (int same = 1; same >= 0; same--) {
        begin_recording(kFull);
        const uint64_t at = stream_alloc(sizeof bank, 64);
        std::memset(cur->mapped + at, same ? 0x11 : 0x22, sizeof bank);
        made[0] = {cur->stream, at, sizeof bank}, made[1] = uniform(kBig, 128 << 10);
        check(cur->stream != made[0].buffer && wrong(b) == !same, same ? "a bank made before the stream moved is right" : "a wrong bank in the stream before was let through");
    }
    ahead_finish();
}

/// (TotK NS2E) A storage buffer's range as build_descriptors binds it: ended with its pool (storage_range.h)
void storage() {
    fresh();
    ahead_reset(1);
    auto H = helper();
    ah::Pkt& k = prepare(1, 0);
    NvnState s{};
    ah::Op o{};
    o.kind = 2, o.ns = 0, o.count = 1, o.index = (uint32_t)-1;
    for (uint32_t at = 0; at < 0x900 && o.index == (uint32_t)-1; at += 16) {   // (the bank's place of storage buffer 0)
        s.ssbo[0][0].addr = 0x10000, s.ssbo[0][0].size = 0x40;
        uint64_t a = 0, n = 0;
        if (tex_desc_memo::c0_ssbo_can_read(0, 0, at)) tex_desc_memo::c0_ssbo_read(s, 0, at, &a, &n);
        if (a == 0x10000) o.index = at;
    }
    check(o.index != (uint32_t)-1, "storage buffer 0 is in the bank");
    pool_lo = 0x10000000, pool_hi = pool_lo + (64ull << 20);
    const auto bind = [&](uint64_t addr, uint64_t size) { return s.ssbo[0][0].addr = addr, s.ssbo[0][0].size = size, ah::storage(*H, k, s, o); };
    check(bind(pool_lo + 0x100, 0x2000) == ah::Y_OK && ah::bound_n == 0x2000, "a buffer inside its pool keeps its size");
    // (the Depths' terrain: another argument read as the size, 259 MB)
    check(bind(pool_hi - (4ull << 20), 0x10301ed8) == ah::Y_OK && ah::bound_n == (4ull << 20), "a storage buffer ends with its pool");
    check(bind(pool_hi + 0x1000, 2ull << 20) == ah::Y_BIND, "outside the game's pools the render thread binds it");
    check(bind(pool_lo, 0) == ah::Y_BIND, "a buffer with no size is the render thread's");
    check(bind(0, 0) == ah::Y_OK && !ah::bound_n, "no buffer, nothing bound");
    ahead_finish();
}

/// The ring goes round: each op gets its own packet, and none is written over before it was passed
void ring() {
    fresh();
    ahead_reset(1);
    int made = 0, wrong = 0, over = 0;
    for (int op = 1; op < 3000; op++) {
        while (made < 3000 && ahead_room()) prepare(++made, 1);
        over += made - op >= (int)ah::kRing;
        if (op % 3 == 0) continue;   // (left out)
        const ah::Pkt* k = take(op);
        wrong += !k || k->at != ops + op;
    }
    check(!over, "a packet was written over before it was passed");
    check(!wrong, "each op gets its own packet");
    check(take(3001) == nullptr, "an op with no packet gets none");
    ahead_finish();
}

/// (TotK NS2E) The helper's core (ahead_core.h)
void core() {
    using namespace ahead_core;
    std::vector<Core> c;
    for (int i = 0; i < 8; i++) c.push_back({3ull << 2 * i, 1});
    for (int i = 16; i < 24; i++) c.push_back({1ull << i, 0});   // (an i7-13700: 8 P-cores of two threads, 8 E-cores)
    const int n = (int)c.size();
    check(pick(c.data(), n, 0xc000, 0, 0xffffff) == 0x3000, "an i7-13700: the P-core below the render thread's");
    check(pick(c.data(), n, 0xc000, 0x3000, 0xffffff) == 0xc00, "the recorder pinned there: one further");
    check(pick(c.data(), n, 0x8000, 0, 0xffffff) == 0x3000 && !pick(c.data(), n, 0x8000, 0, 0xffc000), "never a hyperthread of the render thread's core");
    check(pick(c.data(), n, 0x3, 0, 0xffffff) == 0xc000, "the first core kept: another P-core");
    check(pick(c.data(), n, 0xc000, 0, 0xffcfff) == 0xc00, "a core the process may not run on whole is left out");
    check(pick(c.data(), n, 0xc000, 0, 0xffc000) == 0, "no other P-core: no E-core in its place");
    check(rest(c.data(), n, 0x8000, 0, 0xffc000) == 0xff0000, "kept to no core, it stays off the render thread's");
    check(pick(c.data(), n, 0, 0, 0xffffff) == 0, "the host keeps no core: kept to none");
    // (an Arrow Lake numbers its kinds in turns: 2 P, 4 E, 2 P, 4 E, ...)
    c.clear();
    for (int i = 0; i < 16; i++) c.push_back({1ull << i, i % 6 < 2 ? 1 : 0});
    check(pick(c.data(), 16, 1ull << 12, 0, 0xffff) == 1ull << 7, "an E-core lies below the kept one: the P-core before it");
    c.clear();
    for (int i = 0; i < 6; i++) c.push_back({3ull << 2 * i, 0});
    check(pick(c.data(), 6, 0xc00, 0, 0xfff) == 0x300, "a CPU of one kind: the core below");
    check(by_default(16) == 1 && by_default(6) == 1, "on by itself from 6 cores");
    check(by_default(4) == 0 && by_default(0) == 0, "off by itself on 4 cores, and where they are not known");
}
}   // namespace

int main() {
    taught(), sampled(), refused(), program(), after_a_skipped_one(), camera(), checked(), storage(), ring(), core();
    if (!failed) printf("draw_ahead: all cases hold\n");
    return failed != 0;
}
