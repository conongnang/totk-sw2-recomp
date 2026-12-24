// tests/test_end_discards.py: a module's words read from a file, gpu/vk/end_discards.h run on them, the words written to
// another; the discards found and those that end printed.
#include "end_discards.h"
#include <cstdio>
int main(int, char** argv) {
    std::vector<uint32_t> in, out;
    uint32_t w;
    FILE* f = std::fopen(argv[1], "rb");
    while (std::fread(&w, 4, 1, f) == 1) in.push_back(w);
    std::fclose(f);
    end_discards::Count count;
    const bool changed = end_discards::rewrite(in.data(), in.size(), &out, &count);
    const std::vector<uint32_t>& now = changed ? out : in;
    f = std::fopen(argv[2], "wb");
    std::fwrite(now.data(), 4, now.size(), f), std::fclose(f);
    // (every shorter module too: a cut file is refused, never read past its end)
    for (size_t n = 0; n < in.size(); n++) {
        const std::vector<uint32_t> cut(in.begin(), in.begin() + (std::ptrdiff_t)n);
        std::vector<uint32_t> to;
        end_discards::rewrite(cut.data(), n, &to);
    }
    std::printf("%u %u %d\n", count.discards, count.ended, changed);
}
