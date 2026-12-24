"""What a lost or hung GPU leaves for the player and in the log (gpu/vk/vk_replay.cpp, vk_draw.cpp), with no game and no GPU.

lost_advice (Longshot 8269035c8): the FATAL line of a lost device and of a hang ends in what helps on the system the game
runs on: on Windows a restart of the PC, on Linux where the kernel logs the reset. Before, Windows' players were sent to
dmesg. The line is cut out of device_lost() and the reason out of gpu_hang_watch_start(), and read whole for each system,
with and without the present queue's sentence.

fault_report (Longshot 42f7fa63f): VK_EXT_device_fault's report after a loss was dropped with no line when the driver
answered the second query VK_INCOMPLETE, as one with vendor binary data does. device_fault_report() is cut and run against
a stand-in driver.

Each is built with the change taken out again, too, and must then fail.

python -I -B tests/test_lost_gpu_messages.py --headers <Vulkan-Headers/include> [--cxx g++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import between, block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--headers", type=Path, required=True)
    args = parser.parse_args()
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    reason = between(replay, "                static char why[256];", "                logf(\"vk: GPU hang: the timeline at")
    line = between(replay, "    char lost[", "    replay_fatal(lost);").replace("lost_advice::kHere", "os")
    report = block(draw, "void device_fault_report() {")
    runs = [
        ("lost_advice", {"hang_reason": reason, "lost_line": line}, None),
        ("lost_advice", {"hang_reason": reason, "lost_line": line}, ("lost_line", "lost_advice::text(os)", '""')),
        ("lost_advice", {"hang_reason": reason, "lost_line": line}, ("lost_line", "char lost[512]", "char lost[320]")),
        ("fault_report", {"fault_report": report}, None),
        ("fault_report", {"fault_report": report}, ("fault_report", "r != VK_SUCCESS && r != VK_INCOMPLETE", "r != VK_SUCCESS")),
        ("fault_report", {"fault_report": report},
         ("fault_report", "addrs.resize(std::min<size_t>(addrs.size(), counts.addressInfoCount));", "")),
    ]
    with tempfile.TemporaryDirectory(prefix="lost-gpu-") as tmp:
        for n, (name, cuts, mutant) in enumerate(runs):
            folder = Path(tmp) / str(n)
            folder.mkdir()
            for cut, text in cuts.items():
                if mutant and mutant[0] == cut:
                    if mutant[1] not in text:
                        raise SystemExit("FAIL: %s no longer holds %r: update this check" % (cut, mutant[1]))
                    text = text.replace(mutant[1], mutant[2])
                (folder / (cut + ".inc")).write_text(text + "\n", encoding="utf-8")
            exe = folder / "fixture.exe"
            built = subprocess.run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers",
                                    "-Wno-unused-parameter", "-Wno-unused-but-set-variable",
                                    "-Wno-format-truncation" if "clang" not in args.cxx else "-Wno-unused-const-variable",
                                    "-I", str(folder), "-I", str(ROOT / "tests"), "-I", str(ROOT / "gpu/vk"), "-isystem", str(args.headers),
                                    str(ROOT / "tests" / (name + "_test.cpp")), "-o", str(exe)],
                                   capture_output=True, text=True, timeout=120)
            if built.returncode:
                raise SystemExit("the %s fixture did not build:\n%s" % (name, built.stdout + built.stderr))
            ran = subprocess.run([str(exe)], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=30)
            if bool(ran.returncode) != bool(mutant):
                raise SystemExit("FAIL: %s%s\n%s" % (name, " passes with %r taken out" % mutant[1] if mutant else "", ran.stdout))
    print("PASS: a lost GPU's line says what helps on this system, and its fault report is said whole or in part")


if __name__ == "__main__":
    main()
