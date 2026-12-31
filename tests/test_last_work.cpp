#include <cstdlib>
#include <string>
#include <vector>

#include "last_work.h"

static void want(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %s\n", what), std::exit(1);
}
static bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main() {
    using namespace last_work;
    static Ring r;
    std::vector<std::string> out;
    const auto line = [&](const char* s) { out.push_back(s); };
    const auto pass = [](uint64_t value, uint64_t prog) {
        Item i;
        i.value = value, i.frame = value, i.first = prog, i.last = prog + 1, i.width = 3840, i.height = 2160, i.draws = 7, i.colours = 5, i.depth = true;
        return i;
    };
    r.report(0, 0, true, line);
    want(out.size() == 1, "nothing recorded: one line");

    out.clear();
    r.note(pass(1, 0xa0)), r.note(pass(2, 0xb0));
    Item c;
    c.value = 3, c.frame = 3, c.first = 0xc0;
    r.note(c);
    r.report(1, 3, true, line);
    want(out.size() == 3, "only what is not done");
    want(has(out[0], "finished 1 of 3") && has(out[0], "2 passes"), "how far the GPU came");
    want(has(out[1], "3840x2160, 5 colours and depth, 7 draws, programs 00000000000000b0 to 00000000000000b1") , "the pass");
    want(has(out[2], "dispatch of 00000000000000c0"), "the dispatch");

    // a lost device's counter can be any number
    out.clear();
    r.report(UINT64_MAX, 3, true, line);
    want(out.size() == 4 && has(out[0], "not known"), "a counter past what was sent is not taken");
    out.clear();
    r.report(1, 3, false, line);
    want(out.size() == 4 && has(out[0], "not known"), "no counter read");

    // many: the oldest unfinished, and how many more; the ring goes round
    for (uint64_t v = 4; v < 4 + 3 * kItems; v++) r.note(pass(v, v));
    const uint64_t last = 3 + 3 * kItems;
    out.clear();
    r.report(last - 100, last, true, line);
    want(out.size() == kLines + 2, "no more lines than the most");
    want(has(out[1], ("value " + std::to_string(last - 99) + ":").c_str()), "the oldest unfinished first");
    want(has(out.back(), "and 60 after them"), "the rest counted");
    out.clear();
    r.report(0, last, false, line);
    want(out.size() == kLines + 1 && has(out.back(), ("value " + std::to_string(last) + ":").c_str()), "not known: the newest");

    // the same pass over and over is one line, and what was not sent says so
    static Ring m;
    for (int k = 0; k < 6; k++) m.note(pass(9, 0xe0));
    m.note(pass(10, 0xf0));
    out.clear();
    m.report(8, 9, true, line);
    want(out.size() == 3 && has(out[0], "7 passes") && has(out[1], "(6 times)"), "repeats folded");
    want(!has(out[1], "not sent yet") && has(out[2], "value 10, not sent yet:"), "not sent yet");
    std::printf("last work: ok\n");
}
