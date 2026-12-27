"""A recording the driver could not begin or end is not submitted (gpu/vk/vk_replay.cpp record_check, RX_VK_RECORD_CHECK).

TotK Recomp's upload_failure_check (34ad0c3), for this renderer. A command pool's reset, a command buffer's begin or end that
fails (Vulkan reports a failure while recording at the end) left a broken command buffer, which was submitted all the same.
Checked: begin_recording, submit_recording and part_submit give every such result to record_check; and record_check, compiled:
nothing on success; a refusal logged, then the run stopped with the call's name; a lost device reported as one; with
RX_VK_RECORD_CHECK=0 only logged, at most 8 times. No game, no GPU.

python -I -B tests/test_record_check.py [--cxx clang++]
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
enum VkResult { VK_SUCCESS = 0, VK_ERROR_OUT_OF_HOST_MEMORY = -1, VK_ERROR_OUT_OF_DEVICE_MEMORY = -2, VK_ERROR_DEVICE_LOST = -4 };
struct Fatal { std::string why; };
struct Lost {};
static int logged = 0;
static bool stop_env = true;
static bool env_on_or(const char* name, int) { CHECK(!std::strcmp(name, "RX_VK_RECORD_CHECK")); return stop_env; }
static void logf(const char*, ...) { logged++; }
[[noreturn]] static void device_lost() { throw Lost{}; }
[[noreturn]] static void replay_fatal(const char* why) { throw Fatal{why}; }
@CHECK@
int main(int argc, char**) {
    stop_env = argc < 2;
    record_check(VK_SUCCESS, "a call");
    CHECK(logged == 0);
    bool lost = false;
    try { record_check(VK_ERROR_DEVICE_LOST, "a call"); } catch (const Lost&) { lost = true; }
    CHECK(lost && logged == 1);
    if (stop_env) {
        std::string why;
        try { record_check(VK_ERROR_OUT_OF_DEVICE_MEMORY, "a part's vkEndCommandBuffer"); } catch (const Fatal& f) { why = f.why; }
        CHECK(why == "a part's vkEndCommandBuffer" && logged == 2);
    } else {
        for (int i = 0; i < 20; i++) record_check(VK_ERROR_OUT_OF_HOST_MEMORY, "a call");
        CHECK(logged == 8);
    }
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="g++")
    a = p.parse_args()
    source = (ROOT / "gpu" / "vk" / "vk_replay.cpp").read_text(encoding="utf-8")
    calls = re.compile(r"\bvk(?:ResetCommandPool|BeginCommandBuffer|EndCommandBuffer)\(")
    for head, want in (("Recording& begin_recording(", 4), ("void submit_recording(", 2), ("void part_submit(", 2)):
        body = block(source, head)
        found = 0
        lines = body.splitlines()
        for i, line in enumerate(lines):
            for _ in calls.finditer(line.split("//")[0]):
                found += 1
                taken = "record_check(vk" in line or ("ended = vk" in line and "record_check(ended," in lines[i + 1])
                if not taken:
                    raise SystemExit("%s drops what the driver answered: %s" % (head.split()[-1], line.strip()))
        if found != want:
            raise SystemExit("%s has %d resets, begins and ends, this check knows %d" % (head.split()[-1], found, want))
    with tempfile.TemporaryDirectory(prefix="record-check-") as tmp:
        cpp, exe = Path(tmp) / "fixture.cpp", Path(tmp) / "fixture.exe"
        cpp.write_text(FIXTURE.replace("@CHECK@", block(source, "void record_check(")), encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-static", str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        subprocess.run([str(exe), "off"], check=True)
    print("PASS: a recording the driver could not begin or end stops the run, with the call's name")


if __name__ == "__main__":
    main()
