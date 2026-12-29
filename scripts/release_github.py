"""TotK NS2E's GitHub release: the player's program, one self-contained longshot-builder, built from a commit of
this repository (or of its filtered public history), with SHA256SUMS and the release notes
(docs/dev/reference/releases.md, "This fork's GitHub release"; docs/totk/branch-ci.md). Python's standard library only.
The program is built for the PC it runs on, as a player's from-source build is: Windows' files on Windows, Linux's
(the AppImage, which needs squashfs-tools' mksquashfs and the zstd program) on x86-64 Linux.

    python -I scripts/release_github.py build --version <name> [--out <folder>] [--work <folder>] [--ref <rev>]
                                              [--builder <longshot-builder.exe>] [--jobs N]
    python -I scripts/release_github.py notes --version <name> --out <file> [--ref <rev>] [--repository <owner/name>]
    python -I scripts/release_github.py name --version <name> [--system windows|linux]
    python -I scripts/release_github.py sums --out <folder>
    python -I scripts/release_github.py rust

`build` makes the release's files in --out (default work/release/dist):
1. the commit's source, as git archive's .tar.gz of --ref (default HEAD; the commit in its pax header, one top folder):
   what is committed, never the working tree's changes; with the pipeline list (scripts/totk_pipeline_list.py: keys and
   draw state from this port's own play, never in git) added as assets/pipeline_states/<build>/tour.bin.xz and its note
   tour.md, which the player's build ships first and the setup's shader preparation builds before the first title, as
   TotK Recomp's release carries its shader list. The list is --pipeline-states <file>, else the asset
   totk-pipeline-states.bin.xz of the repository's release `pipeline-states` (gh, GH_TOKEN), which the maintainer
   uploads; --pipeline-states none, or no such asset, or one that is not a list a release may carry: a warning, and the
   release ships none (each pipeline then made when first drawn, as before);
2. a longshot-builder to start from (--builder, else this checkout's, compiled: `dev.py cargo -- build --release -p
   longshot-builder`, which needs `dev.py tools` first);
3. `longshot-builder from-source --archive <it> --commit <it>` (docs/dev/reference/build.md, "A builder from source"):
   tools.lock's Rust and build tools for windows-x64 and Cargo.lock's crates, each checked by its SHA-256; the commit's
   own longshot-builder compiled with the release's dist profile; RenHDrum, the third-party objects and the game's Rust
   for that tree; the pack (the sources, the objects and the tools) appended to the program, read back and checked.
   What it keeps goes in <work>/cache (LONGSHOT_CACHE) and <work>/localappdata (LOCALAPPDATA, for that run only), never
   the user's own folders;
4. that program, run once for its `--version`, which must name the version: on Windows as SETUP_NAME (a windowed one,
   which still speaks in the terminal it is started from), on Linux inside the AppImage LINUX_SETUP_NAME ([appimage]);
5. the same program as TotK-NS2E.exe (TotK-NS2E) with recomplauncher.json beside it, zipped, as RECOMPLAUNCHER_NAME
   (LINUX_RECOMPLAUNCHER_NAME): RecompLauncher reads the manifest at the top of a release's zip and starts the program
   by that name (issue #15);
6. SHA256SUMS (sha256sum's format) of the files in --out.

Leaves out what Longshot's own release does with Tooling's release.py, which this repository has not: the signature by
Longshot's release key (this release is unsigned, and README.md says so), and the deltas and their manifest. Nothing made from a game goes in: from-source reads no dump.

`notes` writes the release notes from NOTES_TEMPLATE (and the release's title, for the workflow). `name` prints the
setup file's name, `rust` tools.lock's Rust version (the workflow's rustup toolchain), `sums` writes SHA256SUMS of a
folder's files: the workflow's, of both systems' files.
"""
import argparse
import hashlib
import io
import os
import posixpath
import re
import shutil
import string
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # (python -I leaves the script's folder off the path)
from helpers import ROOT  # noqa: E402

# The project's name and its setup file's: kept here only, so a rename changes one place (the workflow asks `name`).
PROJECT = "TotK NS2E"
SETUP_NAME = "TotK-NS2E-Setup-{version}-windows-x64.exe"
RECOMPLAUNCHER_NAME = "TotK-NS2E-{version}-windows-x64-recomplauncher.zip"
RECOMPLAUNCHER_PROGRAM = "TotK-NS2E.exe"   # (recomplauncher.json's start.program and prepare.program)
LINUX_SETUP_NAME = "TotK-NS2E-{version}-linux-x64.AppImage"
LINUX_RECOMPLAUNCHER_NAME = "TotK-NS2E-{version}-linux-x64-recomplauncher.zip"
LINUX_PROGRAM = "TotK-NS2E"
# The AppImage project's runtime, which an AppImage starts with: it mounts the image that follows it and starts its
# AppRun (static: it needs no libfuse of the PC's; NOTICE.md has its licences). A dated release's file, by its bytes.
APPIMAGE_RUNTIME = ("https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64",
                    "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d", 944632)
APP_ID = "io.github.conongnang.TotKNS2E"   # (host/posix/display_sdl.c's HOS_APP_ID)
# What the program's windows need on X11 and a PC may not have (builder/crates/build-core/src/x11_libs.rs, which uses them
# only where the system has none, and names them as here): Ubuntu 22.04's, the program's own glibc floor. Launchpad keeps
# every version of a package. Both of libxkbcommon's are of one version, and must be. (url, sha256, size, library)
DEB = "https://launchpad.net/ubuntu/+archive/primary/+files/"
X11_LIBS = (
    (DEB + "libxcb-xkb1_1.14-3ubuntu3_amd64.deb",
     "4cf69af3ff6a60b63f9f6ea6e7d27471114c6bcbcf3f981f7b88f361029e5eb8", 32836, "libxcb-xkb.so.1"),
    (DEB + "libxkbcommon0_1.4.0-1_amd64.deb",
     "a0470edb237d52b71ad41f755c043164abed01423585ed5ea19525b3baaf84f7", 124684, "libxkbcommon.so.0"),
    (DEB + "libxkbcommon-x11-0_1.4.0-1_amd64.deb",
     "e29c40fab6e0f055218aee4c7e60cd61ea82283229d7ac7ac02e226e92a5b0d5", 14368, "libxkbcommon-x11.so.0"),
)
X11_LICENCES = "licences.txt"
# (the archive's one top folder, which from-source takes off)
ARCHIVE_PREFIX = "totk-ns2e/"
NOTES_TEMPLATE = os.path.join(ROOT, ".github", "release-notes.md")
SUMS = "SHA256SUMS"
DEFAULT_REPOSITORY = "conongnang/totk-sw2-recomp"
# (a version's name, as longshot-builder's from-source takes it: 1 to 64 of [A-Za-z0-9._-], a letter or digit first)
VERSION_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$")
# (the builder dev.py cargo makes: the checkout's own target folder, the target .cargo/config.toml names)
DEV_BUILDER = os.path.join(ROOT, "target", "x86_64-pc-windows-gnullvm", "release", "longshot-builder.exe")
LINUX = sys.platform.startswith("linux")


def fail(message):
    sys.exit("release_github: " + message)


def say(message):
    print("release_github: " + message, flush=True)


def setup_name(version, linux=False):
    return (LINUX_SETUP_NAME if linux else SETUP_NAME).format(version=version)


def checked_version(version):
    if not VERSION_RE.match(version or ""):
        fail("--version %r: 1 to 64 of A-Z a-z 0-9 . _ -, a letter or digit first (a tag such as v0.1.0)" % version)
    return version


def git(*args):
    r = subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True, text=True)
    if r.returncode:
        fail("git %s: %s" % (" ".join(args), r.stderr.strip()))
    return r.stdout.strip()


def commit_of(ref):
    commit = git("rev-parse", "--verify", ref + "^{commit}")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        fail("%s is no commit (%s)" % (ref, commit))
    return commit


def rust_version():
    """tools.lock's Rust version (its windows-x64 rust lines; linux-x64's are the same version)"""
    with open(os.path.join(ROOT, "tools.lock"), encoding="utf-8") as f:
        for line in f:
            w = line.split()
            if len(w) > 3 and w[:2] == ["tool", "rust"] and w[3] == "windows-x64":
                return w[2]
    fail("tools.lock has no rust for windows-x64")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def write_sums(folder):
    """SHA256SUMS of every file in folder but itself, sorted, in sha256sum's format (`<hex>  <name>`)"""
    names = sorted(n for n in os.listdir(folder) if n != SUMS and os.path.isfile(os.path.join(folder, n)))
    lines = ["%s  %s\n" % (sha256_file(os.path.join(folder, n)), n) for n in names]
    with open(os.path.join(folder, SUMS), "w", encoding="ascii", newline="\n") as f:
        f.writelines(lines)
    return lines


def recomplauncher_zip(setup, manifest, out, name=RECOMPLAUNCHER_PROGRAM):
    """RecompLauncher's zip `out`: the program `setup` by the `name` players start and `manifest` as recomplauncher.json,
    both at its top. Stored (the program is compressed inside already), with a fixed time: the same files, the same zip.
    The program's mode in it is an executable's, which Linux needs"""
    with open(setup, "rb") as f:
        program = f.read()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        for member, data, mode in ((name, program, 0o755), ("recomplauncher.json", manifest, 0o644)):
            info = zipfile.ZipInfo(member, (2026, 1, 1, 0, 0, 0))
            info.create_system = 3   # (Unix, on Windows too: the mode below is read by it)
            info.external_attr = (0o100000 | mode) << 16
            z.writestr(info, data)
    return out


def download(url, sha256, size, to):
    """The file at `url` as `to`, its size and SHA-256 checked; one that is there already is only checked"""
    if not (os.path.isfile(to) and sha256_file(to) == sha256):
        say("downloading %s (%d KB)" % (url, size >> 10))
        with urllib.request.urlopen(url, timeout=120) as r:
            data = r.read(size + 1)
        if len(data) != size or hashlib.sha256(data).hexdigest() != sha256:
            fail("%s is not the file this script names (%d bytes, sha256 %s)"
                 % (url, len(data), hashlib.sha256(data).hexdigest()))
        with open(to, "wb") as f:
            f.write(data)
    return to


def deb_files(deb):
    """What the Debian package `deb` (an ar archive with a data.tar in it) puts where: {path from /: its bytes, or for a
    link the path it leads to}"""
    with open(deb, "rb") as f:
        data = f.read()
    if not data.startswith(b"!<arch>\n"):
        fail("%s is not a Debian package" % deb)
    at, member, packed = 8, "", b""
    while at + 60 <= len(data):
        name, size = data[at:at + 16].decode("ascii").strip().rstrip("/"), int(data[at + 48:at + 58])
        if name.startswith("data.tar"):
            member, packed = name, data[at + 60:at + 60 + size]
        at += 60 + size + (size & 1)
    if not member:
        fail("%s has no data.tar" % deb)
    if member.endswith(".zst"):
        r = subprocess.run(["zstd", "-dc"], input=packed, capture_output=True)
        if r.returncode:
            fail("zstd could not unpack %s: %s" % (deb, r.stderr.decode("utf-8", "replace").strip()))
        packed = r.stdout
    out = {}
    with tarfile.open(fileobj=io.BytesIO(packed)) as t:   # (.xz and .gz: tarfile's own)
        for m in t.getmembers():
            path = posixpath.normpath("/" + m.name)
            if m.isfile():
                out[path] = t.extractfile(m).read()
            elif m.issym():
                out[path] = posixpath.normpath(posixpath.join(posixpath.dirname(path), m.linkname))
    return out


def x11_libs(work, packages=None):
    """X11_LIBS as {file name: bytes}, each package downloaded into `work` and checked, with their licences in one file.
    `packages`: the packages' files instead (a test's)"""
    names = [url.rsplit("/", 1)[1] for url, _, _, _ in X11_LIBS]
    debs = packages or [download(url, sha256, size, os.path.join(work, name))
                        for (url, sha256, size, _), name in zip(X11_LIBS, names)]
    files = {}
    for deb in debs:   # (together: a package's papers may be links to its sister's)
        files.update(deb_files(deb))

    def read(path):
        at = path
        for _ in range(4):   # (a link, and one it leads to)
            if isinstance(files.get(at), bytes):
                return files[at]
            at = files.get(at)
        fail("Ubuntu's packages have no %s" % path)

    out, licences = {}, []
    for (_, _, _, library), name in zip(X11_LIBS, names):
        out[library] = read("/usr/lib/x86_64-linux-gnu/" + library)
        if not out[library].startswith(b"\x7fELF"):
            fail("%s's %s is no library" % (name, library))
        licence = read("/usr/share/doc/%s/copyright" % name.split("_")[0]).decode("utf-8")
        licences.append("%s, from Ubuntu's package %s\n\n%s" % (library, name, licence))
    out[X11_LICENCES] = ("\n\n" + "=" * 100 + "\n\n").join(licences).encode("utf-8")
    return out


# The AppImage's start. With no arguments and a desktop it is a person's, whose windows ask for what is missing, from a
# terminal too; with any, the program's own command line. The game's folder is never here: the setup asks for one and
# puts the program there (builder/crates/longshot-builder/src/setup.rs, home.rs `appimage`).
APPRUN = """#!/bin/sh
here="${APPDIR:-$(dirname "$(readlink -f "$0")")}"
if [ $# -eq 0 ] && [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && [ "$HOS_HEADLESS" != 1 ]; then
    set -- --output user
fi
exec "$here/usr/bin/%s" "$@"
""" % LINUX_PROGRAM
DESKTOP = """[Desktop Entry]
Type=Application
Name=TotK NS2E
Comment=The Legend of Zelda: Tears of the Kingdom, built from your own copy
Exec=%s
Icon=%s
Terminal=false
Categories=Game;
""" % (LINUX_PROGRAM, APP_ID)


def appdir(program, icon, folder, libs):
    """The AppImage's tree in `folder`: AppRun, the desktop entry and its icon at the top, the program in usr/bin, `libs`
    ([x11_libs]) in a folder of their own in usr/lib, off every search path: the program opens them when it must"""
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(os.path.join(folder, "usr", "bin"))
    for name, text, mode in (("AppRun", APPRUN, 0o755), (APP_ID + ".desktop", DESKTOP, 0o644)):
        path = os.path.join(folder, name)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        os.chmod(path, mode)
    for path in (os.path.join(folder, APP_ID + ".png"), os.path.join(folder, ".DirIcon")):
        shutil.copyfile(icon, path)
        os.chmod(path, 0o644)
    put = os.path.join(folder, "usr", "bin", LINUX_PROGRAM)
    shutil.copyfile(program, put)
    os.chmod(put, 0o755)
    own = os.path.join(folder, "usr", "lib", "totk-ns2e")
    os.makedirs(own)
    for name, data in libs.items():
        with open(os.path.join(own, name), "wb") as f:
            f.write(data)
        os.chmod(os.path.join(own, name), 0o644)
    for at, _, _ in os.walk(folder):
        os.chmod(at, 0o755)
    return folder


def appimage(program, icon, out, work, runtime=None, libs=None):
    """`program` as the AppImage `out`: the runtime, then a squashfs of [appdir] (every file root's, with a fixed time:
    the same files, the same image). `runtime`: its file (default APPIMAGE_RUNTIME, downloaded into work); `libs`:
    [x11_libs]'s (default: downloaded too)"""
    mksquashfs = shutil.which("mksquashfs")
    if not mksquashfs:
        fail("mksquashfs is needed for the AppImage (squashfs-tools)")
    runtime = runtime or download(*APPIMAGE_RUNTIME, os.path.join(work, "appimage-runtime-x86_64"))
    tree = appdir(program, icon, os.path.join(work, "AppDir"), libs or x11_libs(work))
    image = os.path.join(work, "appimage.squashfs")
    if os.path.exists(image):
        os.remove(image)
    env = {k: v for k, v in os.environ.items() if k != "SOURCE_DATE_EPOCH"}   # (it and the times below: refused)
    run([mksquashfs, tree, image, "-root-owned", "-noappend", "-no-xattrs", "-no-progress", "-quiet", "-comp", "zstd",
         "-mkfs-time", "1767225600", "-all-time", "1767225600"], env=env)
    with open(out, "wb") as f:
        for part in (runtime, image):
            with open(part, "rb") as g:
                shutil.copyfileobj(g, f, 1 << 20)
    os.chmod(out, 0o755)
    os.remove(image)
    shutil.rmtree(tree)
    return out


def run(cmd, env=None, cwd=ROOT):
    say("running " + subprocess.list2cmdline(cmd))
    code = subprocess.run(cmd, env=env, cwd=cwd).returncode
    if code:
        fail("%s exited with %d" % (os.path.basename(cmd[0]), code))


def bootstrap_builder(a, work):
    """The longshot-builder that runs from-source: --builder, else this checkout's, compiled"""
    if a.builder:
        if not os.path.isfile(a.builder):
            fail("--builder %s is not there" % a.builder)
        return os.path.abspath(a.builder)
    if LINUX:   # (as scripts/build_linux.sh makes it: tools.lock's Rust, clang and glibc 2.35, not the PC's)
        script = [sys.executable, "-I", os.path.join(ROOT, "scripts", "longshot_builder.py")]
        tools, made = os.path.join(work, "linktools"), os.path.join(work, "bootstrap", "longshot-builder")
        run(script + ["link-tools", tools])
        run(script + ["build", "--target", "linux", "--profile", "release", "--linker",
                      os.path.join(tools, "llvm", "bin", "clang"), "--sysroot", os.path.join(tools, "sysroot"),
                      "--cache", os.path.join(work, "bootstrap-cache"), "--out", made])
        return made
    cmd = [sys.executable, "-I", os.path.join(ROOT, "scripts", "dev.py"), "cargo", "--", "build", "--release",
           "--locked", "-p", "longshot-builder"] + (["-j", str(a.jobs)] if a.jobs else [])
    run(cmd)
    if not os.path.isfile(DEV_BUILDER):
        fail("cargo made no %s" % DEV_BUILDER)
    return DEV_BUILDER


def write_output(**values):
    """Each value for the workflow's later steps (GITHUB_OUTPUT), when it runs in one"""
    path = os.environ.get("GITHUB_OUTPUT")
    if path:
        with open(path, "a", encoding="utf-8") as f:
            for k, v in values.items():
                f.write("%s=%s\n" % (k, v))


LIST_IN_TREE = "assets/pipeline_states/%s/" % "6fc84352f8ff2990"   # (totk_pipeline_list.BUILD: the builder's PlayedLists)


def fetch_pipeline_list(a, work):
    """The pipeline list the release carries and its note, as (list file, note file or None), or None: --pipeline-states
    (a file, or none), else the repository's release asset (gh). Missing or not a list a release may carry: a warning"""
    sys.path.append(os.path.dirname(os.path.abspath(__file__)))   # (after the standard library: scripts/re.py)
    import totk_pipeline_list as tpl
    given = a.pipeline_states
    if given and given.lower() == "none":
        say("no pipeline list (--pipeline-states none): the release ships none")
        return None
    if given:
        path, note = os.path.abspath(given), None
    else:
        into = os.path.join(work, "pipeline-states")
        if os.path.isdir(into):
            shutil.rmtree(into)
        os.makedirs(into)
        cmd = ["gh", "release", "download", tpl.TAG, "--repo", a.repository, "--dir", into, "--pattern", tpl.LIST,
               "--pattern", tpl.NOTE]
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
            code, said = r.returncode, (r.stderr or r.stdout).strip()
        except (OSError, subprocess.TimeoutExpired) as e:
            code, said = 1, str(e)
        path, note = os.path.join(into, tpl.LIST), os.path.join(into, tpl.NOTE)
        if code or not os.path.isfile(path):
            say("WARNING: no pipeline list: the release %s of %s has no %s (%s); the release ships none"
                % (tpl.TAG, a.repository, tpl.LIST, said[:200] or "gh said nothing"))
            return None
    try:
        recs = tpl.check(path)
    except SystemExit as e:
        say("WARNING: the pipeline list is not one a release may carry (%s); the release ships none" % e)
        return None
    say("pipeline list: %s, %d pipelines, sha256 %s" % (path, len(recs), sha256_file(path)))
    return path, (note if note and os.path.isfile(note) else None)


def archive_with(archive, out, files):
    """git archive's .tar.gz `archive` again as `out`, with `files` ({path in the tree: bytes}) added under its one top
    folder, its pax global header (the commit, which from-source checks) kept. A path the archive has already is replaced"""
    with tarfile.open(archive, "r:gz") as src:
        top = next((m.name.split("/")[0] for m in src.getmembers() if m.name), ARCHIVE_PREFIX.rstrip("/"))
        wanted = {top + "/" + rel: data for rel, data in files.items()}
        with tarfile.open(out, "w:gz", format=tarfile.PAX_FORMAT, pax_headers=dict(src.pax_headers)) as dst:
            dirs = set()
            for m in src.getmembers():
                if m.name in wanted:
                    continue
                if m.isdir():
                    dirs.add(m.name.rstrip("/"))
                dst.addfile(m, src.extractfile(m) if m.isfile() else None)
            for name, data in sorted(wanted.items()):
                parts = name.split("/")
                for i in range(2, len(parts)):   # (the folders the archive lacks, as git archive writes them)
                    d = "/".join(parts[:i])
                    if d not in dirs:
                        t = tarfile.TarInfo(d + "/")
                        t.type, t.mode = tarfile.DIRTYPE, 0o775
                        dst.addfile(t)
                        dirs.add(d)
                t = tarfile.TarInfo(name)
                t.size, t.mode = len(data), 0o664
                dst.addfile(t, io.BytesIO(data))
    return out


def cmd_build(a):
    if os.name != "nt" and not (LINUX and os.uname().machine == "x86_64"):
        fail("the release's programs are Windows' and x86-64 Linux's, each built on its own system")
    if LINUX and not shutil.which("mksquashfs"):
        fail("mksquashfs is needed for the AppImage (squashfs-tools)")   # (before the hour's work, not after)
    if LINUX and not shutil.which("zstd"):
        fail("zstd is needed for the AppImage's libraries (zstd)")
    version = checked_version(a.version)
    work = os.path.abspath(a.work or os.path.join(ROOT, "work", "release"))
    out = os.path.abspath(a.out or os.path.join(work, "dist"))
    commit = commit_of(a.ref)
    if git("status", "--porcelain", "--untracked-files=no"):
        say("the working tree has changes that are not committed: the release is built from commit %s alone"
            % commit[:8])
    os.makedirs(work, exist_ok=True)

    # 1. the commit's source
    archive = os.path.join(work, "source-%s.tar.gz" % commit[:12])
    git("archive", "--format=tar.gz", "--prefix=" + ARCHIVE_PREFIX, "-o", archive, commit)
    listed = fetch_pipeline_list(a, work)
    if listed:
        files = {LIST_IN_TREE + "tour.bin.xz": open(listed[0], "rb").read()}
        files[LIST_IN_TREE + "tour.md"] = (open(listed[1], "rb").read() if listed[1] else
                                           b"# TotK NS2E's pipeline list\n\ngiven to the release with --pipeline-states\n")
        archive = archive_with(archive, os.path.join(work, "source-%s-lists.tar.gz" % commit[:12]), files)
    say("source: %s, %d KB, sha256 %s" % (archive, os.path.getsize(archive) >> 10, sha256_file(archive)))

    # 2. a builder to start from; 3. the commit's own, with what it carries
    builder = bootstrap_builder(a, work)
    version_dir = os.path.join(work, "version")
    env = dict(os.environ)
    env["LONGSHOT_CACHE"] = os.path.abspath(a.cache or os.path.join(work, "cache"))
    for k in ("LOCALAPPDATA",) if not LINUX else ("XDG_DATA_HOME", "XDG_CACHE_HOME"):
        env[k] = os.path.join(work, "localappdata")
        os.makedirs(env[k], exist_ok=True)
    for k in ("LONGSHOT_ROOT", "LONGSHOT_PROFILE", "RUSTUP_TOOLCHAIN", "RUSTFLAGS", "CARGO_ENCODED_RUSTFLAGS",
              "CARGO_BUILD_TARGET", "CARGO_TARGET_DIR"):
        env.pop(k, None)
    run([builder, "from-source", "--archive", archive, "--commit", commit, "--out", version_dir, "--name", version,
         "--output", "text"] + (["--jobs", str(a.jobs)] if a.jobs else []), env=env, cwd=work)
    # (the version folder's program: TotK-NS2E.exe, build_driver::play::NAMES; Longshot.exe from a builder before the
    # rename given with --builder)
    names = [os.path.join(version_dir, n) for n in ((LINUX_PROGRAM,) if LINUX else ("TotK-NS2E.exe", "Longshot.exe"))]
    made = next((m for m in names if os.path.isfile(m)), names[0])
    if not os.path.isfile(made):
        fail("from-source made no %s" % made)

    # 4. the setup file, which must say its version
    if os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(out)
    setup = os.path.join(out, setup_name(version, LINUX))
    asked = [setup, "--version"]
    if LINUX:
        appimage(made, os.path.join(ROOT, "assets", "longshot.png"), setup, work)
        # (unpacked, not mounted: a container or a CI machine may have no FUSE)
        asked = [setup, "--appimage-extract-and-run", "--version"]
    else:
        shutil.copyfile(made, setup)
    r = subprocess.run(asked, capture_output=True, text=True, env=env, timeout=300, cwd=work)
    line = (r.stdout + r.stderr).strip()
    if r.returncode or ("longshot-builder %s (source " % version) not in line:
        fail("%s --version said %r (exit %d), not version %s" % (setup, line, r.returncode, version))
    say("%s --version: %s" % (os.path.basename(setup), line))

    # 5. RecompLauncher's zip, its manifest the commit's as the program is
    manifest = subprocess.run(["git", "-C", ROOT, "show", commit + ":recomplauncher.json"], capture_output=True)
    if manifest.returncode:
        fail("commit %s has no recomplauncher.json" % commit[:8])
    zipped = (LINUX_RECOMPLAUNCHER_NAME if LINUX else RECOMPLAUNCHER_NAME).format(version=version)
    launcher = recomplauncher_zip(made, manifest.stdout, os.path.join(out, zipped),
                                  LINUX_PROGRAM if LINUX else RECOMPLAUNCHER_PROGRAM)

    # 6. SHA256SUMS
    for s in write_sums(out):
        say("%s: %s" % (SUMS, s.strip()))
    say("%s: %s, %d bytes, from commit %s" % (PROJECT, setup, os.path.getsize(setup), commit))
    write_output(setup=setup, recomplauncher=launcher, sums=os.path.join(out, SUMS), name=os.path.basename(setup),
                 commit=commit, dist=out)
    return 0


def cmd_notes(a):
    version = checked_version(a.version)
    commit = commit_of(a.ref)
    with open(NOTES_TEMPLATE, encoding="utf-8") as f:
        template = string.Template(f.read())
    setup = setup_name(version)
    text = template.substitute(project=PROJECT, version=version, setup=setup, setup_ps=".\\" + setup,
                               appimage=setup_name(version, True), commit=commit,
                               commit_short=commit[:8], repository=a.repository)
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    say("notes: %s (%s %s, commit %s)" % (a.out, PROJECT, version, commit[:8]))
    write_output(title="%s %s" % (PROJECT, version))
    return 0


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="command", required=True)
    b = sub.add_parser("build", help="the release's files: the setup program, RecompLauncher's zip and SHA256SUMS")
    b.add_argument("--version", required=True, help="the release's name, its tag (v0.1.0)")
    b.add_argument("--out", help="the release's files (default <work>/dist; emptied first)")
    b.add_argument("--work", help="the source archive, from-source's cache and version folder (default work/release)")
    b.add_argument("--cache", help="from-source's cache, LONGSHOT_CACHE (default <work>/cache)")
    b.add_argument("--ref", default="HEAD", help="the commit to release (default HEAD)")
    b.add_argument("--builder",
                   help="a longshot-builder.exe to run from-source with (default: this checkout's, compiled)")
    b.add_argument("--jobs", type=int, help="compilers at once")
    b.add_argument("--pipeline-states",
                   help="the pipeline list to carry (totk_pipeline_list.py make's), or none (default: the release "
                        "pipeline-states' asset)")
    b.add_argument("--repository", default=os.environ.get("GITHUB_REPOSITORY") or DEFAULT_REPOSITORY,
                   help="owner/name on GitHub, whose release pipeline-states has the list (default GITHUB_REPOSITORY)")
    n = sub.add_parser("notes", help="the release notes, from " + os.path.relpath(NOTES_TEMPLATE, ROOT))
    n.add_argument("--version", required=True)
    n.add_argument("--out", required=True)
    n.add_argument("--ref", default="HEAD")
    n.add_argument("--repository", default=os.environ.get("GITHUB_REPOSITORY") or DEFAULT_REPOSITORY,
                   help="owner/name on GitHub (default GITHUB_REPOSITORY, else %s)" % DEFAULT_REPOSITORY)
    m = sub.add_parser("name", help="the setup file's name")
    m.add_argument("--version", required=True)
    m.add_argument("--system", choices=("windows", "linux"), default="windows")
    t = sub.add_parser("sums", help="SHA256SUMS of a folder's files, written into it")
    t.add_argument("--out", required=True)
    sub.add_parser("rust", help="tools.lock's Rust version")
    a = p.parse_args(argv)
    if a.command == "build":
        return cmd_build(a)
    if a.command == "notes":
        return cmd_notes(a)
    if a.command == "name":
        print(setup_name(checked_version(a.version), a.system == "linux"))
        return 0
    if a.command == "sums":
        for line in write_sums(os.path.abspath(a.out)):
            say("%s: %s" % (SUMS, line.strip()))
        return 0
    print(rust_version())
    return 0


if __name__ == "__main__":
    sys.exit(main())
