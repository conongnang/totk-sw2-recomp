"""Issue 18: the log says which work was left out while its pipeline compiled, and whether it ran later
(gpu/vk/left_out.h, vk_draw.cpp, vk_programs.cpp; no game/GPU).

Compiles and runs tests/test_left_out.cpp (the bookkeeping), and checks that each place in vk_draw.cpp that leaves work out
for a pipeline (the ones that count st_pending_skips) reports it, that work recorded is reported too, and that the census
prints the summary.
python -I -B tests/test_left_out.py [--cxx clang++]
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def check_source():
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    dispatch = draw[draw.index("(only the dispatch that started the build waits"):]
    dispatch = dispatch[:dispatch.index("build_descriptors(s, p);")]
    fallback = draw[draw.index("bool fallback_pipelines_ready(Program& p) {"):]
    fallback = fallback[:fallback.index("\n}\n")]
    pipe = draw[draw.index("(TotK NS2E, fix/nostutter) left out only where a later frame draws it again"):]
    pipe = pipe[:pipe.index("dlss_trace_draw(s, p, d, at);")]
    for what, text, left, ran in (("a dispatch", dispatch, "left_out_dispatch(", "left_out_ran("),
                                  ("a mesh fallback's draw", fallback, "left_out_say(", "left_out_ran("),
                                  ("a draw", pipe, "left_out_draw(", "left_out_ran(")):
        if left not in text or text.index(left) > text.index("st_pending_skips++"):
            raise SystemExit(f"{what} left out for its pipeline is not reported ({left})")
        if ran not in text:
            raise SystemExit(f"{what} recorded after it was left out is not reported ({ran})")
    if "left_out_summary()" not in (ROOT / "gpu/vk/vk_programs.cpp").read_text(encoding="utf-8"):
        raise SystemExit("the program census does not say what was left out")
    if "SW(RX_VK_LOG_LEFT_OUT," not in (ROOT / "gpu/vk/switches.def").read_text(encoding="utf-8"):
        raise SystemExit("switches.def lacks RX_VK_LOG_LEFT_OUT")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default = "clang++"
    local = ROOT / "tools/llvm-mingw/bin/clang++.exe"
    if not shutil.which(default) and local.exists():
        default = str(local)
    parser.add_argument("--cxx", default=default)
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="left-out-") as tmp:
        exe = Path(tmp) / "left-out.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/test_left_out.cpp"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
