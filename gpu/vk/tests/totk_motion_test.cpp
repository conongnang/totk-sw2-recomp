// Which of the frame before's draws a TotK draw is, and whether it moved (gpu/vk/totk_motion.h). tests/test_totk_motion.py
#include "../totk_motion.h"

#include <cstdio>
#include <cstdlib>
#include <new>

static size_t made = 0;   // (memory asked for so far)
[[gnu::noinline]] void* operator new(size_t n) {   // (kept whole: GCC takes the pair, inlined, for a mismatch)
    made++;
    if (void* p = std::malloc(n ? n : 1)) return p;
    std::abort();
}
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, size_t) noexcept { std::free(p); }

using namespace totk_motion;
namespace {
void need(bool ok, const char* why) {
    if (!ok) std::fprintf(stderr, "FAIL: %s\n", why), std::exit(1);
}
int reads = 0;
/// A draw of `model` whose place block (c7) is the identity at x, y, z, its materials (c11) of its own
/// then: the frame before, as the renderer asks it whether the draw stands still
void draw(Frame& f, uint64_t model, float x, float y, float z, float material = 0.0f, uint32_t size = 64, const Frame* then = nullptr) {
    Shot s;
    s.model = model, s.banks = 1u << kCamera | 1u << kPlace | 1u << 11;
    float m[16] = {1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z};
    const float c11[4] = {material};
    s.block[kPlace] = f.keep(0x1000 * (f.shots.size() + 1), size, 1, [&](uint8_t* d) { return reads++, std::memcpy(d, m, size), true; });
    s.block[11] = f.keep(0x900000 + f.shots.size() * 64, 16, 1, [&](uint8_t* d) { return std::memcpy(d, c11, 16), true; });
    place_of_blocks(f.data(s.block[kPlace]), size, nullptr, 0, s.place.place);
    if (then) s.still = still_in(f, s, *then);
    f.add(s);
}
/// pair_frames as it is meant: every model's copies in both frames given to pair_by_place, one model at a time
std::vector<int> by_the_rule(const Frame& now, const Frame& then, float reach) {
    std::vector<int> out(now.shots.size(), -1);
    for (size_t first = 0; first < now.shots.size(); first++) {
        const uint64_t model = now.shots[first].model;
        std::vector<dlss_actor::Placed> a, b;
        std::vector<int> at_a, at_b;
        for (size_t i = 0; i < now.shots.size(); i++)
            if (now.shots[i].model == model) a.push_back(now.shots[i].place), at_a.push_back((int)i);
        if (at_a[0] != (int)first) continue;
        for (size_t i = 0; i < then.shots.size(); i++)
            if (then.shots[i].model == model) b.push_back(then.shots[i].place), at_b.push_back((int)i);
        if (b.empty() || a.size() * b.size() > 128 * 128) continue;
        const std::vector<int> pairs = dlss_actor::pair_by_place(a, b, reach);
        for (size_t i = 0; i < pairs.size(); i++)
            if (pairs[i] >= 0) out[(size_t)at_a[i]] = at_b[(size_t)pairs[i]];
    }
    return out;
}
}   // namespace

int main() {
    Frame a, b;
    a.begin(1), b.begin(2);
    draw(a, 1, 10, 0, 0), draw(a, 1, 20, 0, 0), draw(a, 2, 5, 5, 5), draw(a, 3, 0, 0, 0), draw(a, 5, 1, 1, 1, 0.0f, 48);
    // the first two in the other order, the first moved by 0.2; the wall still but for its material; one that jumped away; one
    // not there before; one whose block has another size now
    draw(b, 1, 20, 0, 0), draw(b, 1, 10.2f, 0, 0), draw(b, 2, 5, 5, 5, 7.0f), draw(b, 3, 50, 0, 0), draw(b, 4, 0, 0, 0), draw(b, 5, 1, 1, 1);
    const std::vector<Pair> p = pair_frames(b, a, 1.0f);
    need(p.size() == 6, "a pair for each draw");
    need(p[0].found == Found::Still && p[0].then == 1, "a copy that stands still is its own, though drawn in another order");
    need(p[1].found == Found::Moved && p[1].then == 0, "a copy that moved is found by its place");
    need(p[2].found == Found::Still, "a material that changes moves nothing");
    need(p[3].found == Found::New && p[4].found == Found::New, "too far away, or not there the frame before: no pair");
    need(p[5].found == Found::Other, "a block of another size is another object's");

    // blocks: the same address once a stamp, no more than there is room for
    Frame f;
    f.begin(3);
    reads = 0;
    const auto zero = [](uint8_t* d) { return reads++, std::memset(d, 0, 64), true; };
    const Block k = f.keep(64, 64, 1, zero), k2 = f.keep(64, 64, 1, zero), k3 = f.keep(64, 64, 2, zero);
    need(reads == 2 && k.at == k2.at && k3.at != k.at && k3.at % kAlign == 0, "a block bound again is read once, and again when it may have changed");
    need(!f.keep(128, 64, 1, [](uint8_t*) { return false; }).size, "a block that cannot be read is none");
    size_t n = 0;
    while (f.keep(0x10000 * (n + 1), kBlockBytes, 1, [](uint8_t*) { return true; }).size) need(++n < 1000, "a frame's blocks have a limit");
    need(f.bytes.size() <= kFrameBytes, "a frame's blocks stay under their limit");
    f.begin(4);
    need(f.bytes.empty() && f.keep(64, 64, 2, zero).size == 64 && reads == 3, "a new frame keeps nothing of the last");

    // the rule: 10 % of the old value, 1 at the least, 4 at the most; integers are not compared
    const auto like = [](float x, float y) { bool c; return similar((const uint8_t*)&x, (const uint8_t*)&y, 4, &c) && c; };
    need(like(0.5f, 1.4f) && !like(0.5f, 1.6f) && like(3003.9f, 3000.0f) && !like(3004.1f, 3000.0f) && like(21.9f, 20.0f), "similar's limits");
    const uint32_t i = 7, j = 700;
    bool changed = false;
    need(similar((const uint8_t*)&i, (const uint8_t*)&j, 4, &changed) && changed, "an integer that changed is a change, and no reason to refuse");

    // the place of a skinned model: the mean of its bones, what is not finite left out
    float bones[24] = {1, 0, 0, 2, 0, 1, 0, 4, 0, 0, 1, 6, 1, 0, 0, 4, 0, 1, 0, 8, 0, 0, 1, 10};
    float at[3];
    place_of_blocks(nullptr, 0, (const uint8_t*)bones, sizeof bones, at);
    need(at[0] == 3 && at[1] == 6 && at[2] == 8, "the mean of the bones' places");
    bones[15] = NAN;
    place_of_blocks(nullptr, 0, (const uint8_t*)bones, sizeof bones, at);
    need(at[0] == 2 && at[1] == 4 && at[2] == 6, "a bone that is not finite is left out");

    // models of one copy and of many, most of them near where they were, some gone, some new, one with too many copies, one
    // whose place is not finite, identities that share their low bits: the pairs are those the rule gives
    std::srand(7);
    const auto unit = [] { return (float)std::rand() / (float)RAND_MAX; };
    for (int round = 0; round < 40; round++) {
        Frame then, now;
        then.begin(1), now.begin(2);
        for (int k = 0; k < 150; k++) {
            const uint64_t model = (uint64_t)(std::rand() % (round % 2 ? 40 : 400)) << 32 | 5;
            const float x = unit() * 6, y = unit() * 6, z = unit() * 6;
            if (std::rand() % 8) draw(then, model, x, y, z);
            if (std::rand() % 8) draw(now, model, x + unit() * 0.9f, y, z);
        }
        draw(then, 1, 0, 0, 0), draw(now, 1, 0, 0, 0);
        now.shots.back().place.place[0] = NAN;
        if (round == 3)
            for (int k = 0; k < 130; k++) draw(then, 2, (float)k, 0, 0), draw(now, 2, (float)k, 0, 0);
        const std::vector<int> want = by_the_rule(now, then, 1.0f);
        const std::vector<Pair> got = pair_frames(now, then, 1.0f);
        for (size_t i = 0; i < want.size(); i++) {
            need(got[i].then == want[i], "a draw is not paired as pair_by_place says");
            need((got[i].found == Found::New) == (want[i] < 0), "a pair that says New, or no pair that does not");
        }
    }
    // what is known to stand still as it is noted. A row of one model's copies, the ones past the first few drawn in the frame
    // before's order: each its own; the last of them moves, by the place its neighbour had
    Frame row, next;
    row.begin(1), next.begin(2);
    for (int k = 0; k < 40; k++) draw(row, 9, (float)k * 0.5f, 0, 0);
    for (int k = 0; k < 40; k++) draw(next, 9, (float)k * 0.5f + (k == 39 ? 0.3f : 0.0f), 0, 0, (float)k, 64, &row);
    const std::vector<Pair> q = pair_frames(next, row, 1.0f);
    for (int k = 0; k < 40; k++) {
        need(next.shots[(size_t)k].still == (k == 39 ? -1 : k), "a copy that stands still is known by its bytes, and one that moved is not");
        need(q[(size_t)k].then == k && q[(size_t)k].found == (k == 39 ? Found::Moved : Found::Still), "a copy that moved among those that stand still");
    }
    // drawn in the other order, and one of them gone: the others are still found or left to the pairs, never given one that moved
    Frame other;
    other.begin(3);
    for (int k = 39; k > 0; k--) draw(other, 9, (float)k * 0.5f + (k == 39 ? 0.3f : 0.0f), 0, 0, 0.0f, 64, &next);
    const std::vector<Pair> back = pair_frames(other, next, 1.0f);
    for (int k = 0; k < 39; k++)
        need(back[(size_t)k].then == 39 - k && back[(size_t)k].found == Found::Still, "copies drawn in the other order are their own");
    // one that came to 0.1 from a neighbour that stands still at 0: it was at 0.9, the nearer place was the neighbour's own
    Frame two, went;
    two.begin(1), went.begin(2);
    draw(two, 6, 0, 0, 0), draw(two, 6, 0.9f, 0, 0);
    draw(went, 6, 0, 0, 0, 0.0f, 64, &two), draw(went, 6, 0.1f, 0, 0, 0.0f, 64, &two);
    const std::vector<Pair> w = pair_frames(went, two, 1.0f);
    need(w[0].found == Found::Still && w[0].then == 0 && w[1].found == Found::Moved && w[1].then == 1, "the place of what stands still is given to no other");
    // the same moved, for a frame, then standing still where it went: still, and moving again after it: moved from there
    Frame on[4];
    const float at_x[4] = {0, 0.25f, 0.25f, 0.5f};
    for (int k = 0; k < 4; k++) {
        on[k].begin((uint64_t)k + 1);
        draw(on[k], 8, at_x[k], 0, 0, 0.0f, 64, k ? &on[k - 1] : nullptr);
        if (k) need(pair_frames(on[k], on[k - 1], 1.0f)[0].found == (k == 2 ? Found::Still : Found::Moved), "a thing that stops and goes again");
    }
    need(on[2].shots[0].still == 0 && on[2].shots[0].place.place[0] == 0.25f, "what stands still has its place for the next frame");

    // the ledge the opening jump starts from: 5,500 draws that write the scene's depth, nearly all of them standing still. All have
    // room, and what stands still asks for no memory of its own: only for lists as long as the frame, at most a few dozen times
    Frame turn[2];
    size_t still = 0, asked = 0;
    for (int frame = 1; frame <= 4; frame++) {
        Frame &now = turn[frame & 1], &then = turn[~frame & 1];
        const size_t before = made;
        now.begin((uint64_t)frame);
        for (int k = 0; k < 5500 && now.shots.size() < kFrameShots; k++) draw(now, 1000 + (uint64_t)k, (float)k, 0, 0, 0.0f, 64, &then);
        still = 0;
        for (const Pair& q : pair_frames(now, then, 1.0f)) still += q.found == Found::Still;
        asked = made - before;
    }
    std::fprintf(stderr, "of 5500 draws that stand still %zu seen to, memory asked for %zu times a frame\n", still, asked);
    const bool room = still == 5500, lean = asked < 64;
    if (!room) std::fprintf(stderr, "draws of the opening's ledge are left out for room\n");
    if (!lean) std::fprintf(stderr, "memory is asked for by the draw, though nothing moves\n");
    need(room && lean, "a frame of many draws that stand still");

    Frame none;
    none.begin(1);
    need(pair_frames(none, a, 1.0f).empty() && pair_frames(b, none, 1.0f)[0].found == Found::New, "a frame of no draws");
    std::puts("all checks passed");
}
