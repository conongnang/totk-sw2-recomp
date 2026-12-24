// The FATAL line of a lost or hung GPU says what helps on each system (gpu/vk/lost_advice.h; vk_replay.cpp device_lost and
// gpu_hang_watch_start, cut). On Windows it said only where Linux logs the reset.
#include "mini_check.h"
#include "lost_advice.h"
#include <cstdint>
#include <cstdio>
#include <string>

using lost_advice::Os;
static struct { bool present_queue_supported = false; uint32_t present_family = 0, queue_family = 0; } dev;

static bool src_has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

static std::string hang_reason(int still) {
#include "hang_reason.inc"
    return why;
}

static std::string fatal_line(const char* why, Os os) {
#include "lost_line.inc"
    return lost;
}

TEST_CASE("the restart on Windows, the kernel's log on Linux, neither on a Mac") {
    const std::string hung = hang_reason(30), refused(200, 'x');   // (longer than any reason device_lost is given)
    CHECK(src_has(hung, "the GPU hung: no submission finished in 30 s"));
    CHECK(src_has(hung, "device lost"));   // (the builder's crash facts read these words)
    for (const char* why : {hung.c_str(), (const char*)nullptr, refused.c_str()})
        for (int presents = 0; presents < 3; presents++) {   // (0: on the game's queue; 1, 2: a queue of their own)
            dev.present_queue_supported = presents != 0;
            dev.present_family = presents == 2;
            for (Os os : {Os::Windows, Os::Linux, Os::Other}) {
                const std::string line = fatal_line(why, os);
                CHECK(line.rfind(why ? why : "the GPU device was lost (VK_ERROR_DEVICE_LOST)", 0) == 0);
                CHECK(src_has(line, "Restart your PC") == (os == Os::Windows));
                CHECK(src_has(line, "dmesg") == (os == Os::Linux));
                CHECK(src_has(line, "The presents were on a queue of their own") == (presents != 0));
                if (presents) CHECK(line.ends_with("please report your GPU and driver"));   // (whole, not cut short)
            }
        }
}

TEST_CASE("the game's own line is this system's") {
#if defined(_WIN32)
    CHECK(lost_advice::kHere == Os::Windows);
#elif defined(__linux__)
    CHECK(lost_advice::kHere == Os::Linux);
#else
    CHECK(lost_advice::kHere == Os::Other);
#endif
}

int main() { return mini_check::run_all(); }
