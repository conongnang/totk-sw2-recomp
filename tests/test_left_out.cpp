// Issue 18's bookkeeping of work left out while its pipeline compiles (gpu/vk/left_out.h; no game, no GPU).
#include "../gpu/vk/left_out.h"

#include <cstdio>
#include <thread>
#include <vector>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %s\n", what), failures++;
}

int main() {
    using namespace left_out;
    Tally t;
    Entry e;
    check(t.summary().empty(), "nothing left out: nothing to say");
    check(!t.waiting(1) && !t.ran(1, e), "work never left out is not told of");

    // (a movie's networks, frame after frame, do not use up the lines of the dispatches after them)
    int lines = 0;
    for (uint64_t f = 10; f < 70; f++)
        for (uint64_t k = 100; k < 112; k++) lines += t.left(k, k, Kind::kNetwork, f);
    check(lines == kLines[(int)Kind::kNetwork], "the networks have their own few lines");
    check(t.left(7, 0xaf003b33804cbdbfull, Kind::kDispatch, 80), "a dispatch after a movie has its line");
    check(!t.left(7, 0xaf003b33804cbdbfull, Kind::kDispatch, 81), "and one line, not one a frame");
    check(t.waiting(7), "it is waited for");
    std::string s = t.summary();
    check(s.find("dispatch: 1 left out 2 times, 0 ran later") != std::string::npos, "counted");
    check(s.find("not run since: af003b33804cbdbf (dispatch, frames 80 to 81)") != std::string::npos, "the one that never ran is named first");
    check(t.ran(7, e) && e.times == 2 && e.first == 80 && e.last == 81 && e.key == 0xaf003b33804cbdbfull, "its run is told with what was lost");
    check(!t.waiting(7) && !t.ran(7, e), "once");
    check(t.summary().find("af003b33804cbdbf") == std::string::npos, "and it is no longer named");

    // (a draw into a target drawn every frame: counted, no line; into an older one: a line)
    check(!t.left(20, 20, Kind::kDraw, 90) && !t.ran(20, e), "a repeated draw has no line");
    check(t.left(21, 21, Kind::kDrawOld, 90), "a draw into an older target has one");
    s = t.summary(1);
    check(s.find("(draw into older targets, frames 90 to 90)") != std::string::npos && s.find(" and 12 more") != std::string::npos,
          "the list is cut, what it leaves out counted");

    // (from several recording threads)
    std::vector<std::thread> th;
    for (uint64_t n = 0; n < 4; n++)
        th.emplace_back([&t, n] {
            Entry x;
            for (uint64_t i = 0; i < 2000; i++) t.left(1000 + n * 10000 + i, i, Kind::kDraw, i), t.ran(1000 + n * 10000 + i, x);
        });
    for (auto& x : th) x.join();
    check(t.summary().find("draw: 8001 left out 8001 times, 8001 ran later") != std::string::npos, "threads' counts add up");
    if (!failures) std::printf("left out: ok\n");
    return failures ? 1 : 0;
}
