"""A stage's code key (gpu/vk/vk_shader.cpp code_key) leaves out the pointer the game relocates into its control section.

The control section's last 8 bytes (+0xd0) hold an offset in the game's shader archive, which the build's census reads,
and an address of that run's heap once the game has loaded the archive. Keyed with them, a stage the census holds had
another key in play (TotK translated about 136 programs in play after every prepared build). Builds the real
hash_bytes and code_key and checks: two controls that differ only in +0xd0..+0xd7 give one key; a difference anywhere
before +0xd0 (the stage kind at +0x56, the code's size at +0x44) or in the code gives another.

python -I -B tests/test_code_key_relocated.py [--cxx clang++]
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHADER = ROOT / "gpu" / "vk" / "vk_shader.cpp"


def block(text, marker):
    start = text.index(marker)
    at = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[at] == "{") - (text[at] == "}")
        at += 1
    return text[start:at]


def compiler(name):
    found = shutil.which(name) if name else None
    if found:
        return found
    for n in ("g++", "clang++"):
        if shutil.which(n):
            return shutil.which(n)
    local = ROOT / "tools" / "llvm-mingw" / "bin" / "clang++.exe"
    return str(local) if local.exists() else None


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cxx", default="")
    a = ap.parse_args()
    cxx = compiler(a.cxx)
    if not cxx:
        raise SystemExit("test_code_key_relocated: no C++ compiler (pass --cxx)")
    src = SHADER.read_text(encoding="utf-8")
    cpp = r"""
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
constexpr uint32_t kControlSize = 0xd8;
@HASH@
@KEY@
int main() {
    uint8_t a[kControlSize], b[kControlSize], code[64];
    for (uint32_t i = 0; i < kControlSize; i++) a[i] = (uint8_t)(i * 7 + 1);
    for (uint32_t i = 0; i < sizeof code; i++) code[i] = (uint8_t)(i * 13 + 5);
    std::memcpy(b, a, sizeof a);
    const uint64_t base = code_key(a, code, sizeof code);
    int bad = 0;
    // (the archive's offset against a heap address: one key)
    const uint64_t addr = 0x7ffe3f41f7ull;
    std::memcpy(b + 0xd0, &addr, 8);
    if (code_key(b, code, sizeof code) != base) bad |= 1;
    // (anything before it, or the code: another key)
    for (uint32_t at : {0x38u, 0x44u, 0x56u, 0xcfu}) {
        std::memcpy(b, a, sizeof a);
        b[at] ^= 1;
        if (code_key(b, code, sizeof code) == base) bad |= 2;
    }
    code[10] ^= 1;
    if (code_key(a, code, sizeof code) == base) bad |= 4;
    // (the caller's control is left as it was)
    for (uint32_t i = 0; i < kControlSize; i++) if (a[i] != (uint8_t)(i * 7 + 1)) bad |= 8;
    std::printf("%d\n", bad);
    return bad;
}
"""
    cpp = cpp.replace("@HASH@", block(src, "uint64_t hash_bytes(const void* p")).replace(
        "@KEY@", block(src, "uint64_t code_key(const uint8_t* ctl"))
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        (tmp / "t.cpp").write_text(cpp, encoding="utf-8")
        exe = tmp / "t.exe"
        subprocess.run([cxx, "-std=c++20", "-O1", str(tmp / "t.cpp"), "-o", str(exe)], check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit("test_code_key_relocated: failed (%s): 1 the relocated pointer changed the key, 2 a control "
                             "byte before it did not, 4 the code did not, 8 the caller's control was changed"
                             % r.stdout.strip())
    print("test_code_key_relocated: ok")


if __name__ == "__main__":
    main()
