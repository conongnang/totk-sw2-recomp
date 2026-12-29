"""The host's files that a Linux build compiles use no Windows name host/posix lacks (issue 24).

host/posix/windows.h stands for <windows.h> on Linux and has only what the host's code calls. A file that uses another
Windows name builds on Windows and stops every Linux build. A PC with llvm-mingw can see that without Linux: each file of
the Linux list (builder/crates/build-compile/src/plan.rs, host_sources) is parsed with _WIN32 undefined and host/posix's
windows.h first, and a name the compiler does not know counts when llvm-mingw's own Windows headers declare it. (Names of
Linux's headers, which are not here, are not counted.)

And vk_memory.cpp's verify walk takes the larger of two addresses of one type where uint64_t is unsigned long.

python -I -B tests/test_host_names_linux.py [--cc clang] [--cxx clang++]
"""
import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cc", "{cc}", "--cxx", "{cxx}"]
RUN_ALL_SKIP = {"linux": "a Linux build compiles these files with Linux's own headers"}

ROOT = Path(__file__).resolve().parents[1]
# (Linux's and the libraries' headers this PC may lack: empty stand-ins, so that a file is read to its end)
EMPTY = """arpa/inet.h dav1d/dav1d.h dlfcn.h elf.h fcntl.h ifaddrs.h link.h linux/audit.h linux/filter.h linux/futex.h
linux/landlock.h linux/seccomp.h linux/perf_event.h libavcodec/avcodec.h libavformat/avformat.h libavutil/avutil.h
libavutil/imgutils.h libavutil/opt.h libswscale/swscale.h libswresample/swresample.h net/if.h netdb.h netinet/in.h
netinet/tcp.h opus.h opus_multistream.h poll.h pwd.h sys/epoll.h sys/eventfd.h sys/file.h sys/inotify.h sys/ioctl.h
sys/mman.h sys/prctl.h sys/random.h sys/resource.h sys/sendfile.h sys/socket.h sys/statvfs.h sys/syscall.h sys/sysmacros.h
sys/sysinfo.h sys/timerfd.h sys/uio.h sys/un.h sys/utsname.h sys/vfs.h sys/wait.h termios.h ucontext.h execinfo.h
zstd.h zstd_errors.h""".split()
UNKNOWN = re.compile(r"^(.+?):(\d+):\d+: error: (?:unknown type name|use of undeclared identifier|call to undeclared (?:library )?function) '(\w+)'", re.M)


def linux_sources():
    plan = (ROOT / "builder/crates/build-compile/src/plan.rs").read_text(encoding="utf-8")
    m = re.search(r"linux && matches!\(f, ([^)]*)\)", plan)
    if not m:
        raise SystemExit("plan.rs's host_sources no longer names what a Linux build leaves out: update this check")
    out = set(re.findall(r'"([^"]+)"', m.group(1))) | {"pgo_rt.c", "mingw_msvc_shims.c"}   # (the last is empty but for mingw)
    return [f for f in sorted((ROOT / "host").glob("*.c")) if f.name not in out] + sorted((ROOT / "game").glob("*.c"))


def windows_names(cc):
    include = Path(cc).resolve().parent.parent / "include"
    if not (include / "winbase.h").is_file():
        include = Path(cc).resolve().parent.parent / "x86_64-w64-mingw32" / "include"
    if not (include / "winbase.h").is_file():
        return None
    text = []
    for f in include.glob("*.h"):
        # (not Winsock's: its names are the sockets' everywhere)
        if not f.name.startswith("winsock") and re.fullmatch(r"(win\w*|\w+api|\w+apiset|minwin\w*|tlhelp32|psapi|mmsystem|knownfolders|shlobj\w*)\.h", f.name):
            text.append(f.read_text(encoding="utf-8", errors="replace"))
    return {n for n in re.findall(r"\b[A-Za-z_]\w{4,}\b", "\n".join(text)) if n.lower() != n}   # (all lower case: C's own)


def host_check(cc):
    names = windows_names(cc)
    if names is None:
        print("SKIP: no llvm-mingw headers beside", cc)
        return
    with tempfile.TemporaryDirectory(prefix="host-linux-") as tmp:
        for h in EMPTY:
            (Path(tmp) / h).parent.mkdir(parents=True, exist_ok=True)
            (Path(tmp) / h).write_text("", encoding="utf-8")

        def look(f):
            cmd = [cc, "-U_WIN32", "-U_WIN64", "-UWIN32", "-D__linux__=1", "-D_GNU_SOURCE", "-DAF_INET=2", "-std=gnu11", "-fms-extensions",
                   "-fsyntax-only", "-Wno-everything", "-Werror=implicit-function-declaration", "-ferror-limit=0",
                   "-fno-caret-diagnostics", "-I", str(ROOT / "host/posix"), "-I", tmp, "-I", str(ROOT / "host"),
                   "-I", str(ROOT / "builder/rt"), str(f)]
            said = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace").stderr
            cut = re.search(r"^(.*fatal error: .*)$", said, re.M)
            return f, {n: line for path, line, n in UNKNOWN.findall(said) if n in names and "mingw" not in path}, cut and cut.group(1)

        files = linux_sources()
        with concurrent.futures.ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
            found = list(pool.map(look, files))
    short = [f"{f.name}: {cut}" for f, _, cut in found if cut]
    if short:
        raise SystemExit("not read to the end (add the header to EMPTY):\n" + "\n".join(short))
    bad = [f"{f.relative_to(ROOT).as_posix()}:{line}: {n}" for f, unknown, _ in found for n, line in unknown.items()]
    if bad:
        raise SystemExit("Windows names host/posix/windows.h does not have, in files a Linux build compiles:\n  " + "\n  ".join(bad))
    print(f"PASS: {len(files)} host files use no Windows name host/posix lacks")


def walk_check(cxx):
    source = (ROOT / "gpu/vk/vk_memory.cpp").read_text(encoding="utf-8")
    lines = [s.strip() for s in source.splitlines() if "at = g == guest_pools.end() ?" in s]
    if len(lines) != 1:
        raise SystemExit("vk_memory.cpp's verify walk changed: update this check")
    fixture = ("#include <algorithm>\n#include <vector>\nnamespace linux_types {\nusing uint64_t = unsigned long;   // (as Linux has it)\n"
               "struct Range { uint64_t lo, hi; };\nuint64_t next(uint64_t at, const Range& p, const std::vector<Range>& guest_pools,\n"
               "              std::vector<Range>::const_iterator g) {\n    " + lines[0] + "\n    return at;\n}\n}\nint main() {}\n")
    r = subprocess.run([cxx, "-std=c++20", "-fsyntax-only", "-x", "c++", "-"], input=fixture, text=True, capture_output=True)
    if r.returncode:
        raise SystemExit("vk_memory.cpp's verify walk does not compile where uint64_t is unsigned long:\n" + r.stderr[:600])
    print("PASS: the verify walk's addresses are of one type on Linux too")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    failed = []
    for check, tool in ((host_check, args.cc), (walk_check, args.cxx)):
        try:
            check(shutil.which(tool) or tool)
        except SystemExit as e:
            failed.append(str(e))
    if failed:
        raise SystemExit("\n".join(failed))


if __name__ == "__main__":
    main()
