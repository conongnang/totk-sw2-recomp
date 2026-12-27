// (TotK NS2E) RX_VK_DRAW_AHEAD: whether it is on by itself, and the core its helper thread is kept to (ahead.h, vk_replay.cpp
// ahead_level, ahead_main), from the CPU's cores alone, with no Windows here: tests/draw_ahead_test.cpp.
#pragma once
#include <cstdint>

namespace mkwvk::ahead_core {

/// The switch's value when it is not set, from the physical cores the process may run on (usable_cores; 0 unknown): on from 6, as in
/// Longshot, whose measurements these are: on 4 cores without SMT the helper takes the time of the game's own threads (10.21 to
/// 11.55 ms a frame), on the Steam Deck it gave no more fps for 12 to 14 % more CPU time. With TotK, on an i7-13700 and an RX 6800
/// in Hyrule Field: 9.14 to 8.58 ms a frame (docs/totk/branch-ls-drawahead.md)
constexpr int by_default(unsigned cores) { return cores >= 6 ? 1 : 0; }

/// A physical core: its logical processors, and its kind (Windows' EfficiencyClass: a hybrid CPU's performance cores have the highest)
struct Core {
    uint64_t mask;
    int cls;
};

/// The helper works beside the render thread for the whole frame, so it is given a core of the fastest kind that is neither the
/// render thread's (kept: the core the host keeps free of the game's threads, hos_reserved_cpus), nor a hyperthread of it, nor the
/// recorder's (taken: RX_VK_RECORDER_PIN), and that the process may run on whole. The next one below the kept core where there is
/// one: the host keeps the last core of the fastest kind. (Longshot shifts the kept mask down by its own width, which is an
/// efficiency core where a hybrid CPU numbers its kinds in turns, as Arrow Lake does.)
/// 0: none fits, or the host keeps no core: then the helper is kept to no core (rest)
constexpr uint64_t pick(const Core* cores, int n, uint64_t kept, uint64_t taken, uint64_t process) {
    if (!kept) return 0;
    int fast = -1;
    for (int i = 0; i < n; i++)
        if (cores[i].cls > fast) fast = cores[i].cls;
    uint64_t below = 0, any = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t m = cores[i].mask;
        if (!m || cores[i].cls != fast || (m & ~process) || (m & (kept | taken))) continue;
        if (m > any) any = m;
        if (m < kept && m > below) below = m;
    }
    return below ? below : any;
}

/// Where the helper may run when it is kept to no core: all the process's processors but those of the cores the render thread and
/// the recorder are kept to. 0: nothing is left
constexpr uint64_t rest(const Core* cores, int n, uint64_t kept, uint64_t taken, uint64_t process) {
    uint64_t off = kept | taken;
    for (int i = 0; i < n; i++)
        if (cores[i].mask & (kept | taken)) off |= cores[i].mask;
    return process & ~off;
}

}   // namespace mkwvk::ahead_core
