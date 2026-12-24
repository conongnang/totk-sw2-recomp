// (TotK NS2E) The stage libraries a preparation leaves for later (vk_draw.cpp: warm_libraries, libraries_later_*).
//
// A first preparation built the two stage libraries of every kept program (88,000, 242 s of a 448 s build on a 32-thread PC),
// though the pipeline list names one program in twenty. With RX_VK_LIBS_LATER=1 it builds the listed programs' alone; the
// others' are built in play, on a few threads below the game's priority:
//  - wanted: a program the game has just created and no list names. Before anything else, and handed to the draws' links;
//  - the rest: one after the other, a part of one thread's time, on a PC with threads to spare (rest_share).
// What is built goes into a pipeline cache of its own and from there into play files, which the next start merges.
//
// The record (longshot_libraries_later.bin) says which preparation left them (its stamp) and what was built since, so each start
// goes on where the last one ended. It is only appended to: a header, then an entry when a program is begun and one when it is
// done. A program begun kGiveUp times and never done is left out: its compile may be what ended the game. No Vulkan here:
// tests/libraries_later_test.cpp.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace libraries_later {

constexpr uint64_t kMagic = 0x3152544C42494Cull;   // "LIBLTR1"
constexpr int kGiveUp = 2;
enum : uint64_t { kBegun = 1, kDone = 2 };

/// What a record says of the programs of preparation `stamp`
struct Read {
    bool ours = false;                             // (the file is there and that preparation's)
    std::unordered_set<uint64_t> done, given_up;
};
inline Read read(const std::string& path, uint64_t stamp) {
    Read r;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return r;
    uint64_t e[2];
    r.ours = std::fread(e, sizeof e, 1, f) == 1 && e[0] == kMagic && e[1] == stamp;
    std::unordered_map<uint64_t, int> begun;
    while (r.ours && std::fread(e, sizeof e, 1, f) == 1) {   // (an entry cut short by a kill is the last, and not read)
        if (e[1] == kBegun) begun[e[0]]++;
        else if (e[1] == kDone) r.done.insert(e[0]);
    }
    std::fclose(f);
    for (const auto& [key, n] : begun)
        if (n >= kGiveUp && !r.done.count(key)) r.given_up.insert(key);
    return r;
}
/// A new record, nothing built yet
inline bool begin(const std::string& path, uint64_t stamp) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const uint64_t e[2] = {kMagic, stamp};
    const bool wrote = std::fwrite(e, sizeof e, 1, f) == 1;
    return std::fclose(f) == 0 && wrote;
}

/// The record as play adds to it
class Log {
public:
    ~Log() { if (f_) std::fclose(f_); }
    /// Opened to add to; an entry a kill cut short is taken off first, or every later one would be read out of step
    bool open(const std::string& path) {
        f_ = std::fopen(path.c_str(), "r+b");
        if (!f_) return false;
        std::fseek(f_, 0, SEEK_END);
        const long at = std::ftell(f_);
        return at >= 16 && std::fseek(f_, at - at % 16, SEEK_SET) == 0;
    }
    void add(uint64_t key, uint64_t what) {
        std::lock_guard lk(mu_);
        const uint64_t e[2] = {key, what};
        if (f_) std::fwrite(e, sizeof e, 1, f_), std::fflush(f_);
    }

private:
    std::mutex mu_;
    FILE* f_ = nullptr;
};

/// The programs wanted now, each once a run, in the order the game made them
class Wants {
public:
    bool add(uint64_t key) {
        std::lock_guard lk(mu_);
        if (!seen_.insert(key).second) return false;
        q_.push_back(key);
        return true;
    }
    bool take(uint64_t* key) {
        std::lock_guard lk(mu_);
        if (q_.empty()) return false;
        *key = q_.front(), q_.pop_front();
        return true;
    }

private:
    std::mutex mu_;
    std::deque<uint64_t> q_;
    std::unordered_set<uint64_t> seen_;
};

/// The threads for the wanted ones: an eighth of the CPUs the game may use, one to four
inline unsigned threads(unsigned cpus) { return std::clamp(cpus / 8, 1u, 4u); }
/// The rest's share of one thread, in percent: none under 12 CPUs, where the game's own threads fill them; half of one from
/// there. `set`: RX_VK_LIBS_LATER_REST, -1 when it is not set
inline int rest_share(unsigned cpus, int set) { return set >= 0 ? std::min(set, 100) : cpus >= 12 ? 50 : 0; }
/// How long to sleep after `worked_ms` of the rest, for `share` percent of a thread
inline double rest_sleep_ms(double worked_ms, int share) {
    return share <= 0 ? 1000.0 : std::min(worked_ms * (100 - share) / share, 2000.0);
}

}  // namespace libraries_later
