// The write-back of a texture smaller than a page beside memory the CPU writes (gpu/vk/shared_page.h; no game, no GPU)
#include "../gpu/vk/shared_page.h"
#include <cstdio>

static int failures;
#define CHECK(c) do { if (!(c)) std::printf("line %d: %s\n", __LINE__, #c), failures++; } while (0)

/// flush_finish's write: the texels where no run says the CPU's bytes stay
static void put(std::vector<uint8_t>& mem, uint64_t at, const std::vector<uint8_t>& texels, const shared_page::Runs& cpu) {
    for (uint64_t i = 0; i < texels.size(); i++) {
        bool keep = false;
        for (const auto& [a, b] : cpu) keep |= i >= a && i < b;
        if (!keep) mem[at + i] = texels[i];
    }
}

int main() {
    using namespace shared_page;
    // TotK's set whose box was lost: 0x1192d7db00 and 0x1192d7dd00, 0x200 bytes each, a buffer up to 0x1192d7dac0 before them
    CHECK(watched(0x1192d7db00, 0x200));
    CHECK(watched(0x1000, 0x200));
    CHECK(!watched(0x1000, 0x1000));             // (its page to itself: the page's mark is its own)
    CHECK(watched(0x1800, 0x1000));              // (two halves)
    CHECK(!watched(0x1000, 0x2000) && !watched(0x1000, 0));
    CHECK(!watched((1ull << 40) + 0x100, 0x200));   // (a virtual pool's: the pages' marks are not asked there)

    std::vector<uint8_t> page(4096, 0);
    const std::vector<uint8_t> was(page.begin() + 0xb00, page.begin() + 0xd00);
    std::vector<uint8_t> box(0x200, 0);
    for (int i = 0; i < 16; i++) box[i] = (uint8_t)(0x30 + i);
    std::memset(page.data(), 0x55, 0xac0);       // (the CPU writes the buffer beside it: the page is marked)
    Runs cpu{{0, 0x200}};
    CHECK(narrow(cpu, was.data(), page.data() + 0xb00, was.size()) == 0x200);
    CHECK(cpu.empty());
    put(page, 0xb00, box, cpu);
    CHECK(std::memcmp(page.data() + 0xb00, box.data(), box.size()) == 0);   // (the box is read)
    CHECK(page[0xabf] == 0x55 && page[0xac0] == 0);

    // What the CPU did write in the texture since the drawing stays
    std::vector<uint8_t> now = was;
    now[0x41] = 7, now[0x44] = 8, now[0x1ff] = 9;
    cpu = {{0, 0x200}};
    CHECK(narrow(cpu, was.data(), now.data(), was.size()) == 0x200 - 12);
    CHECK((cpu == Runs{{0x40, 0x48}, {0x1fc, 0x200}}));
    std::vector<uint8_t> mem = now;
    put(mem, 0, box, cpu);
    CHECK(mem[0] == 0x30 && mem[0x41] == 7 && mem[0x44] == 8 && mem[0x1ff] == 9);

    // A run over a part (its second page only), one that starts between words, one past what was copied
    cpu = {{0x100, 0x200}};
    CHECK(narrow(cpu, was.data(), now.data(), was.size()) == 0x100 - 4 && (cpu == Runs{{0x1fc, 0x200}}));
    cpu = {{0x42, 0x46}};
    CHECK(narrow(cpu, was.data(), now.data(), was.size()) == 2 && (cpu == Runs{{0x44, 0x46}}));
    cpu = {{0x1f0, 0x210}};
    CHECK(narrow(cpu, was.data(), now.data(), was.size()) == 12 && (cpu == Runs{{0x1fc, 0x200}, {0x200, 0x210}}));
    if (!failures) std::printf("ok\n");
    return failures != 0;
}
