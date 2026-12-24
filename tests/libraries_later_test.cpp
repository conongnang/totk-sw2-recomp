// gpu/vk/libraries_later.h alone: the record of the stage libraries left to play, across starts, and the shares of the CPUs
#include "../gpu/vk/libraries_later.h"

#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace libraries_later;

int main(int, char** argv) {
    const std::string path = argv[1];
    // (no record: nothing was left)
    CHECK(!read(path, 7).ours);
    CHECK(begin(path, 7));
    CHECK(read(path, 7).ours && read(path, 7).done.empty());
    // (another translator's or driver's says nothing)
    CHECK(!read(path, 8).ours);
    {
        Log log;
        CHECK(log.open(path));
        log.add(1, kDone);                          // (the preparation's)
        log.add(2, kBegun), log.add(2, kDone);      // (built in play)
        log.add(3, kBegun);                         // (the game ended in it)
    }
    {
        const Read r = read(path, 7);
        CHECK(r.done.count(1) && r.done.count(2) && !r.done.count(3) && r.done.size() == 2);
        CHECK(r.given_up.empty());                  // (once may be the window's close: tried again)
    }
    // (an entry a kill cut short: not read, and the next ones are still in step)
    if (FILE* f = std::fopen(path.c_str(), "ab")) std::fwrite("half an", 7, 1, f), std::fclose(f);
    CHECK(read(path, 7).done.size() == 2);
    {
        Log log;
        CHECK(log.open(path));
        log.add(3, kBegun);
        log.add(4, kBegun), log.add(4, kDone);
        // (read while it is open, as a second look at it would)
        CHECK(read(path, 7).done.count(4));
    }
    {
        const Read r = read(path, 7);
        CHECK(r.done.size() == 3);
        CHECK(r.given_up.size() == 1 && r.given_up.count(3));   // (twice begun, never done)
    }
    // (begun twice and done the third time is done)
    {
        Log log;
        CHECK(log.open(path));
        log.add(3, kBegun), log.add(3, kDone);
    }
    CHECK(read(path, 7).given_up.empty() && read(path, 7).done.count(3));
    // (a new record starts over)
    CHECK(begin(path, 9) && read(path, 9).ours && read(path, 9).done.empty());

    // (each wanted program once, the first made first)
    Wants w;
    uint64_t k = 0;
    CHECK(!w.take(&k));
    CHECK(w.add(5) && w.add(6) && !w.add(5));
    CHECK(w.take(&k) && k == 5 && !w.add(5) && w.take(&k) && k == 6 && !w.take(&k));

    CHECK(threads(4) == 1 && threads(8) == 1 && threads(16) == 2 && threads(32) == 4 && threads(64) == 4);
    // (a small PC's threads are the game's; the switch says otherwise)
    CHECK(rest_share(8, -1) == 0 && rest_share(12, -1) == 50 && rest_share(8, 25) == 25 && rest_share(32, 0) == 0 && rest_share(32, 500) == 100);
    CHECK(rest_sleep_ms(40, 50) == 40 && rest_sleep_ms(40, 25) == 120 && rest_sleep_ms(40, 100) == 0 && rest_sleep_ms(1e6, 50) == 2000);
    std::puts("ok");
}
