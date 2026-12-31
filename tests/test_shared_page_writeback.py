"""A texture smaller than a page is written back though the CPU wrote beside it on its page (gpu/vk/shared_page.h, issue #37;
no game/GPU): TotK's camera read a zero box for its subject every other frame and never named it."""
import argparse
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "g++"]

ROOT = Path(__file__).resolve().parents[1]


def check_source():
    """texture_written copies the memory at each drawing, before the generation it is compared by moves on, and flush_finish
    narrows the CPU's runs before it writes"""
    src = (ROOT / "gpu/vk/vk_texture.cpp").read_text(encoding="utf-8")
    note = src[src.index("static void shared_page_note(Texture& t, uint64_t gen) {"):]
    order = ["!shared_page::watched(t.gpu, t.guest_size) || (t.gpu_written && t.gpu_gen == gen)",
             "host->gpu_read(t.gpu, t.drawn_over.data(), t.drawn_over.size())",
             "void texture_written(Texture* tex, const char* why) {", "shared_page_note(*tex, gen);", "tex->gpu_gen = gen;"]
    finish = src[src.index("bool flush_finish(Flush& f, bool gpu_ok) {"):]
    order2 = ["memory_written_runs(t.gpu, t.guest_size, t.gpu_gen, cpu_runs);",
              "shared_page::narrow(cpu_runs, t.drawn_over.data(), now.data(), now.size())", "const auto write_back = "]
    for text, needles in ((note, order), (finish, order2)):
        at = 0
        for needle in needles:
            at = text.find(needle, at)
            if at < 0:
                raise SystemExit("vk_texture.cpp no longer has, in order: " + needle)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="shared-page-") as tmp:
        exe = Path(tmp) / "shared-page"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                        str(ROOT / "tests/test_shared_page_writeback.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
