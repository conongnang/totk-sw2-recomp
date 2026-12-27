"""Game-free (Linux's import code, on any PC): a guest pool larger than one dma-buf may be is a sparse buffer, bound on the
queue that binds sparse memory. RADV before Mesa 25.1 does that on a queue family of its own only: the import was refused
there. The families' choice (gpu/vk/dma_buf_queue.h), the queue asked for as the device is made (vk_main.cpp) and the
import with its locks (vk_memory.cpp), compiled from the sources with stand-in Vulkan calls.

python -I -B tests/test_import_sparse_queue.py --headers <the Vulkan headers' include folder> [--cxx g++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

ROOT = Path(__file__).resolve().parents[1]


def between(text, start, end):
    assert text.count(start) == 1, start
    i = text.index(start)
    return text[i:text.index(end, i)]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--headers", type=Path, required=True)
    p.add_argument("--cxx", default="g++")
    a = p.parse_args()
    memory = (ROOT / "gpu/vk/vk_memory.cpp").read_text(encoding="utf-8")
    device = (ROOT / "gpu/vk/vk_main.cpp").read_text(encoding="utf-8")
    fixture = (ROOT / "tests/import_sparse_queue_test.cpp").read_text(encoding="utf-8")
    for mark, code in [
            ("/* ACTUAL */", block(memory, "bool import_dma_buf_pieces(") + "\n" + block(memory, "bool import_dma_buf(")),
            ("/* ASK */", between(device, "    const uint32_t bind_family = dev.dma_buf_import",
                             "    // (longshot) The queues' global priority (VK_KHR_global_priority")),
            ("/* FETCH */", between(device, "    dev.dma_buf_sparse_queue = VK_NULL_HANDLE;", "    {\n"))]:
        assert fixture.count(mark) == 1
        fixture = fixture.replace(mark, code)
    with tempfile.TemporaryDirectory(prefix="import-sparse-queue-") as temp:
        cpp, exe = Path(temp) / "fixture.cpp", Path(temp) / "fixture.exe"
        cpp.write_text(fixture, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers",
                        "-Wno-unused-function", "-I" + str(a.headers), "-I" + str(ROOT / "gpu/vk"), str(cpp), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == "__main__":
    main()
