// The eviction's pass, the dead targets' sweep and drawn_others (gpu/vk/vk_texture.cpp), as they stand in the source, over a table of made-up
// textures that counts each step taken through it: tests/test_texture_table_walks.py cuts them out and builds this file around them.
#include <algorithm>
#include "settings_stand_in.h"   // (settings_start(): the cut code's)
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../gpu/vk/dead_targets.h"
#include "../gpu/vk/evict_retire.h"
#include "../gpu/vk/keep_rendered.h"
#include "../gpu/vk/sieve_evict.h"
#include "../gpu/vk/target_overlap.h"
#include "../gpu/vk/tex_btree_get_fast.h"
#include "../gpu/vk/vram_compact.h"

namespace mkwvk {
struct Texture {   // (the fields the cut code reads)
    uint64_t gpu = 0, guest = 0, guest_size = 0, last_frame = 0, last_written = 0, first_written = 0, first_render_frame = 0, last_value = 0;
    uint64_t bytes = 0, pad = 0;
    uint32_t levels = 1, layers = 1, depth = 1, width = 0, height = 0, id = 0, release_gen = 0;
    int nvn_format = 0;
    bool gpu_written = false, released = false, retiring = false, gpu_listed = false;
    const void* table_key = nullptr;
    std::atomic<uint8_t> sieve_visited{0};
};
using Key = uint64_t;
static uint64_t steps;   // (entries of the table looked at in a walk)
/// The table, its iterators counting: a walk over all of it and one over a bucket
struct Table {
    struct Mixed {   // (as KeyHash spreads them: a new entry lands anywhere in the walk's order, not at its front)
        size_t operator()(Key k) const { return (size_t)((k ^ k >> 7) * 0x9E3779B97F4A7C15ull >> 20); }
    };
    using Map = std::unordered_map<Key, std::unique_ptr<Texture>, Mixed>;
    Map m;
    template <class It> struct Counted {
        It it;
        auto& operator*() const { return *it; }
        auto* operator->() const { return &*it; }
        Counted& operator++() { return ++it, ++steps, *this; }
        bool operator!=(const Counted& o) const { return it != o.it; }
        bool operator==(const Counted& o) const { return it == o.it; }
    };
    using iterator = Counted<Map::iterator>;
    iterator begin() { return {m.begin()}; }
    iterator end() { return {m.end()}; }
    Counted<Map::local_iterator> begin(size_t b) { return {m.begin(b)}; }
    Counted<Map::local_iterator> end(size_t b) { return {m.end(b)}; }
    size_t bucket_count() const { return m.bucket_count(); }
    size_t size() const { return m.size(); }
    iterator find(const Key& k) { return {m.find(k)}; }
    iterator erase(iterator i) { return {m.erase(i.it)}; }
};
Table textures;
std::unordered_multimap<uint64_t, Texture*> by_gpu;
uint64_t frame_no = 1, total_bytes = 0, retiring_bytes = 0;
struct AheadHold { AheadHold() {} };
#include LISTS
#if !GPU_LIST
std::vector<Texture*> gpu_textures;   // (the source before the fix has no such list)
#endif
std::map<uint64_t, std::pair<uint64_t, uint64_t>> gpu_owned;
GpuOwnedBTree gpu_owned_btree;
int tex_btree_fast_cur_mode() { return 1; }
void sync_gpu_owned_mode(int) {}
std::atomic<uint64_t> chk_checks{0}, chk_hits{0}, chk_mismatches{0};
bool flushable(const Texture&) { return true; }
uint64_t dead_min_unused_presents() { return 1; }
bool stale_alias_on() { return true; }
bool target_layers_over_on() { return true; }
bool finalized_obsolete(const Texture&) { return false; }   // (its own check: test_target_retention.py)
void logf(const char*, ...) {}
void watch_tex(const Texture*, const char*) {}
bool remade_log_on() { return false; }
std::mutex evicted_mu;
struct Evicted { uint64_t frame; bool rendered; };
std::unordered_map<uint64_t, Evicted> evicted_at;
std::unordered_map<const Texture*, uint64_t> remade;
uint64_t evicted_key(uint64_t gpu, uint32_t, uint32_t, uint32_t) { return gpu; }
uint64_t st_dead_swept, st_dead_swept_bytes;
std::map<uint32_t, uint64_t> went;   // (a texture's number -> the present it went at)
void destroy_later(Texture& t, uint64_t) { went[t.id] = frame_no, total_bytes -= std::min(total_bytes, t.bytes + t.pad); }
void forget_gpu(Texture* t) {
    auto [a, b] = by_gpu.equal_range(t->gpu);
    for (auto it = a; it != b; ++it)
        if (it->second == t) return (void)by_gpu.erase(it);
}
#include SWEEP
#include OTHERS
vram_compact::AgeClock ages;   // (no marks: a texture's age is its presents unused)

/// The pass's choice at one present (cut from texture_frame, with the locals it reads before it)
std::vector<Texture*> choose(uint64_t completed, bool sweep, uint64_t budget) {
    const bool known = true;
    const uint64_t used = 1ull << 30, allowed = 8ull << 30;   // (far from the driver's limit)
    const uint64_t evict_to = 0, rule_to = 0, hold_to = 0;
#include PASS
    std::vector<Texture*> out;
    for (const auto& e : evict) out.push_back(e.tex);
    return out;
}
}  // namespace mkwvk

using namespace mkwvk;

static int fails;
#define CHECK(name, cond) do { if (!(cond)) { std::printf("FAIL: %s (line %d)\n", name, __LINE__); fails++; } } while (0)

static Texture* make(uint64_t gpu, uint64_t bytes, bool drawn) {
    static uint32_t ids;
    auto t = std::make_unique<Texture>();
    Texture* p = t.get();
    p->id = ++ids, p->gpu = p->guest = gpu, p->guest_size = p->bytes = bytes, p->last_frame = frame_no;
    if (drawn) {
        p->gpu_written = p->gpu_listed = true, p->first_render_frame = p->first_written = p->last_written = frame_no;
        rendered_targets.push_back(p), gpu_textures.push_back(p);
    }
    p->table_key = &textures.m.emplace(p->id, std::move(t)).first->first;
    by_gpu.emplace(gpu, p);
    total_bytes += bytes;
    return p;
}
static void take_out(const std::vector<Texture*>& gone) {   // (what the pass chose: not through the code under test, and no step counted)
    for (Texture* t : gone) {
        destroy_later(*t, 0), forget_gpu(t);
        std::erase(rendered_targets, t), std::erase(gpu_textures, t);
        textures.m.erase(t->id);
    }
}
static void present(uint64_t budget) {   // (texture_frame's gate)
    frame_no++;
    if (dead_targets::pass_due(frame_no)) take_out(choose(frame_no, total_bytes <= budget, budget));
    else dead_targets_sweep(frame_no);
}

int main() {
    constexpr uint64_t kBig = 1ull << 60;   // (a budget nothing comes near)
    constexpr int kTextures = 15000, kPresents = 1200;
    // (1) a long play: what was sampled once stays in the table; a frame's transient target moves along its heap, each over half the last
    std::vector<uint32_t> plain;
    for (int i = 0; i < kTextures; i++) plain.push_back(make(0x100000000ull + i * 0x100000ull, 64 << 10, false)->id);
    Texture* kept = make(0x80000000ull, 1 << 20, true);             // (a target nothing is drawn over)
    Texture* size_a = make(0x90000000ull, 1 << 20, true);           // (the dynamic resolution's old size, and the new one at the same start)
    Texture* from_memory = make(0xA0000000ull, 1 << 20, false);     // (a texture from memory whose storage a target took)
    const uint32_t kept_id = kept->id, a_id = size_a->id, m_id = from_memory->id;
    frame_no++;
    make(0x90000000ull, 2 << 20, true), make(0xA0000000ull, 1 << 20, true);
    const uint64_t since = frame_no;
    std::vector<std::pair<uint32_t, uint64_t>> transient;   // (its number, the present it was drawn at)
    steps = 0;
    uint64_t most = 0;
    for (int i = 0; i < kPresents; i++) {
        Texture* t = make(0x10000000ull + i * 0x80000ull, 1 << 20, true);
        transient.push_back({t->id, frame_no});
        const uint64_t before = steps;
        present(kBig);
        most = std::max(most, steps - before);
    }
    std::printf("%d textures, %d presents with a dead target each: %llu entries of the table walked a present, %llu at most\n", kTextures, kPresents,
                (unsigned long long)(steps / kPresents), (unsigned long long)most);
    CHECK("a present within the budget walks a fiftieth of the table at most, on average", steps / kPresents <= kTextures / 50);
    CHECK("and never a fifth of it at once", most <= kTextures / 5);
    bool early = true, all = true;
    for (size_t i = 0; i + 4 < transient.size(); i++) {
        const auto it = went.find(transient[i].first);
        all &= it != went.end(), early &= it != went.end() && it->second <= transient[i].second + 3;
    }
    CHECK("every dead target went", all);
    CHECK("within three presents of its own", early);
    CHECK("a target of another size at the same storage goes after 120 presents and at the next pass",
          went.count(a_id) && went[a_id] >= since + 119 && went[a_id] <= since + 131);
    CHECK("a texture from memory whose storage a target took goes within 120 presents more", went.count(m_id) && went[m_id] >= since + 119 && went[m_id] <= since + 251);
    CHECK("a target nothing is drawn over stays", !went.count(kept_id));
    size_t left = 0;
    for (uint32_t id : plain) left += textures.m.count(id);
    CHECK("no other texture goes", left == plain.size());

    // (2) who drew over whom, without the table's walk
    std::vector<const Texture*> ask{kept, nullptr};
    steps = 0;
    Texture* over = make(0x80080000ull, 1 << 20, true);   // (from another start)
    const std::vector<uint64_t> other = drawn_others(ask);
    CHECK("the newest drawing over a texture's storage is found", other.size() == 2 && other[0] == over->last_written && other[1] == 0);
    CHECK("without a walk through the table", steps == 0);

    // (3) over the budget: those used once first, the oldest of them first, until seven eighths of it are left
    for (int i = 0; i < kTextures; i++) {
        Texture* t = textures.m[plain[i]].get();
        t->last_frame = 1 + (uint64_t)(i * 7919 % kTextures) % 900, t->sieve_visited = i % 3 == 0;
    }
    total_bytes = 0;
    for (auto& kv : textures.m) total_bytes += kv.second->bytes;
    const uint64_t budget = total_bytes / 10 * 9;
    const std::vector<Texture*> chosen = choose(frame_no, false, budget);
    uint64_t freed = 0, last = 0;
    bool ordered = true;
    for (const Texture* t : chosen) {
        freed += t->bytes;
        if (t->gpu_written) continue;
        ordered &= !t->sieve_visited && t->last_frame >= last, last = t->last_frame;
    }
    CHECK("over the budget textures go", freed > 0);
    CHECK("those used once, the oldest first", ordered);
    CHECK("until seven eighths of the budget are left, no further", total_bytes - freed <= budget / 8 * 7 && total_bytes - freed + (2 << 20) > budget / 8 * 7);
    if (!fails) std::puts("PASS: the table is not walked at each present, and what goes still goes");
    return fails ? 1 : 0;
}
