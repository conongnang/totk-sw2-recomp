"""The GitHub release's zips for RecompLauncher (scripts/release_github.py recomplauncher_zip; issue #15): the program and
recomplauncher.json at its top, the program by the name the manifest starts and builds with, executable, the same files
giving the same zip; the AppImage's tree and its start (issue 24), the libraries it carries for a window on X11 (as the
program names them) and how they are read from their packages; and the workflow opens its window and publishes them all.
A stand-in program, runtime and packages, no game file, no network. (The AppImage itself is made where mksquashfs is.)

python -I -B tests/test_release_recomplauncher_zip.py
"""
import importlib.util
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("release_github", ROOT / "scripts" / "release_github.py")
rel = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rel)


class RecompLauncherZip(unittest.TestCase):
    def test_the_program_and_the_manifest_are_at_the_top(self):
        manifest = (ROOT / "recomplauncher.json").read_bytes()
        with tempfile.TemporaryDirectory() as d:
            setup = Path(d) / rel.setup_name("v9.9.9")
            setup.write_bytes(b"MZ a stand-in program")
            one = Path(rel.recomplauncher_zip(str(setup), manifest, str(Path(d) / "one.zip")))
            two = Path(rel.recomplauncher_zip(str(setup), manifest, str(Path(d) / "two.zip")))
            self.assertEqual(one.read_bytes(), two.read_bytes())
            with zipfile.ZipFile(one) as z:
                self.assertEqual(z.namelist(), [rel.RECOMPLAUNCHER_PROGRAM, "recomplauncher.json"])
                self.assertEqual(z.read(rel.RECOMPLAUNCHER_PROGRAM), setup.read_bytes())
                self.assertEqual(z.read("recomplauncher.json"), manifest)
        profile = json.loads(manifest)
        for step in ("start", "prepare"):
            self.assertIn(rel.RECOMPLAUNCHER_PROGRAM, profile[step]["program"])

    def test_linux_s_program_is_there_by_its_name_and_executable(self):
        manifest = (ROOT / "recomplauncher.json").read_bytes()
        with tempfile.TemporaryDirectory() as d:
            program = Path(d) / "made"
            program.write_bytes(b"\x7fELF a stand-in program")
            made = rel.recomplauncher_zip(str(program), manifest, str(Path(d) / "l.zip"), rel.LINUX_PROGRAM)
            with zipfile.ZipFile(made) as z:
                self.assertEqual(z.namelist(), ["TotK-NS2E", "recomplauncher.json"])
                info = z.getinfo("TotK-NS2E")
                self.assertEqual((info.create_system, info.external_attr >> 16), (3, 0o100755))
        for step in ("start", "prepare"):
            self.assertIn(rel.LINUX_PROGRAM, json.loads(manifest)[step]["program"])

    def test_the_workflow_publishes_every_file(self):
        text = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        publish = text[text.index("  publish:\n"):]
        self.assertIn("needs: [windows, linux]", publish)
        for name in (rel.SETUP_NAME, rel.LINUX_SETUP_NAME, rel.RECOMPLAUNCHER_NAME, rel.LINUX_RECOMPLAUNCHER_NAME):
            self.assertIn('"dist/%s"' % name.format(version="$VERSION"), publish)
        self.assertIn('"${files[@]}"', next(line for line in publish.splitlines() if "gh release create" in line))
        self.assertLess(publish.index("release_github.py sums"), publish.index("gh release create"))


LIBS = {name: b"\x7fELF a stand-in library" for _, _, _, name in rel.X11_LIBS}


def deb(path, files, links=(), kind="xz"):
    """A Debian package as dpkg-deb makes one: `files` {path: bytes}, `links` [(path, target)]"""
    data = io.BytesIO()
    with tarfile.open(fileobj=data, mode="w:xz" if kind == "xz" else "w") as t:
        for name, body in files.items():
            m = tarfile.TarInfo("./" + name)
            m.size = len(body)
            t.addfile(m, io.BytesIO(body))
        for name, target in links:
            m = tarfile.TarInfo("./" + name)
            m.type, m.linkname = tarfile.SYMTYPE, target
            t.addfile(m)
    body = data.getvalue()
    if kind == "zst":
        body = subprocess.run(["zstd", "-qc"], input=body, capture_output=True, check=True).stdout
    with open(path, "wb") as f:
        f.write(b"!<arch>\n")
        # (an odd member first: the next one starts at an even place)
        for name, b in (("debian-binary", b"2.0"), ("control.tar.xz", b"control"), ("data.tar." + kind, body)):
            f.write(("%-16s%-12d%-6d%-6d%-8s%-10d`\n" % (name, 0, 0, 0, "100644", len(b))).encode() + b)
            f.write(b"\n" if len(b) & 1 else b"")
    return str(path)


class X11Libraries(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.dir)

    def packages(self, kind="xz", elf=b"\x7fELF "):
        """Stand-ins of X11_LIBS's packages, laid out as Ubuntu's are; the last one's papers a link to its sister's"""
        made = []
        for url, _, _, library in rel.X11_LIBS:
            package = url.rsplit("/", 1)[1].split("_")[0]
            lib, doc = "usr/lib/x86_64-linux-gnu/" + library, "usr/share/doc/%s/copyright" % package
            files, links = {lib + ".0.0": elf + library.encode()}, [(lib, library + ".0.0")]
            if package == "libxkbcommon-x11-0":
                links.append((doc, "../libxkbcommon0/copyright"))
            else:
                files[doc] = b"the licence of " + package.encode()
            made.append(deb(self.dir / (package + ".deb"), files, links, kind))
        return made

    def test_each_is_read_from_its_package_with_its_licence(self):
        for kind in ("xz", "zst"):
            if kind == "zst" and not shutil.which("zstd"):
                continue
            libs = rel.x11_libs(str(self.dir), self.packages(kind))
            self.assertEqual(list(libs), [name for _, _, _, name in rel.X11_LIBS] + [rel.X11_LICENCES])
            for _, _, _, name in rel.X11_LIBS:
                self.assertEqual(libs[name], b"\x7fELF " + name.encode())
            said = libs[rel.X11_LICENCES].decode()
            self.assertEqual((said.count("the licence of libxkbcommon0"), said.count("the licence of libxcb-xkb1")), (2, 1))
        with self.assertRaises(SystemExit):
            rel.x11_libs(str(self.dir), self.packages(elf=b"text "))
        with self.assertRaises(SystemExit):
            rel.x11_libs(str(self.dir), self.packages()[1:])

    def test_the_program_names_them_as_the_release_does(self):
        rust = (ROOT / "builder/crates/build-core/src/x11_libs.rs").read_text(encoding="utf-8")
        wanted = re.search(r'const WANTED: &str = "([^"]+)"', rust).group(1)
        listed = re.search(r"pub const FILES: \[&str; 3\] = \[([^\]]+)\]", rust).group(1).replace("WANTED", '"%s"' % wanted)
        self.assertEqual(re.findall(r'"([^"]+)"', listed), [name for _, _, _, name in rel.X11_LIBS])
        self.assertIn('LICENCES: &str = "%s"' % rel.X11_LICENCES, rust)
        # (libxkbcommon-x11 reads libxkbcommon's own structures)
        versions = {name.split("_")[1] for name in (url.rsplit("/", 1)[1] for url, _, _, _ in rel.X11_LIBS)
                    if name.startswith("libxkbcommon")}
        self.assertEqual(len(versions), 1)
        tree = Path(rel.appdir(__file__, str(ROOT / "assets" / "longshot.png"), str(self.dir / "AppDir"),
                               rel.x11_libs(str(self.dir), self.packages())))
        self.assertIn('with_file_name("lib").join("totk-ns2e")', rust)
        self.assertEqual(sorted(p.name for p in (tree / "usr/lib/totk-ns2e").iterdir()),
                         sorted([name for _, _, _, name in rel.X11_LIBS] + [rel.X11_LICENCES]))

    def test_the_workflow_opens_the_window_without_them_on_the_system(self):
        text = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        linux = text[text.index("  linux:\n"):text.index("  publish:\n")]
        step = next(s for s in linux.split("      - name: ") if "linux_window_check.sh" in s)
        self.assertIn("ubuntu:22.04", step)
        self.assertIn(rel.LINUX_SETUP_NAME.format(version="$VERSION"), step)
        self.assertLess(linux.index("linux_window_check.sh"), linux.index("actions/upload-artifact"))
        script = (ROOT / "scripts" / "linux_window_check.sh").read_text(encoding="utf-8")
        rust = (ROOT / "builder/crates/build-core/src/x11_libs.rs").read_text(encoding="utf-8")
        beside = re.search(r'BESIDE: &str = "([^"]+)"', rust).group(1)
        self.assertIn("/%s\"" % beside, script)
        self.assertNotIn("\r", (ROOT / "scripts" / "linux_window_check.sh").read_bytes().decode())


@unittest.skipUnless(sys.platform.startswith("linux"), "an AppImage is made and started on Linux")
class AppImage(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.dir)
        self.program = self.dir / "program"
        self.program.write_text('#!/bin/sh\nprintf "%s|" "$@"\n')
        self.icon = ROOT / "assets" / "longshot.png"

    def said(self, folder, args, **env):
        base = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY", "HOS_HEADLESS", "APPDIR")}
        run = subprocess.run([str(folder / "AppRun"), *args], env={**base, **env}, capture_output=True, text=True, check=True)
        return run.stdout

    def test_its_tree_and_what_it_starts(self):
        folder = Path(rel.appdir(str(self.program), str(self.icon), str(self.dir / "AppDir"), LIBS))
        entry = (folder / (rel.APP_ID + ".desktop")).read_text()
        self.assertIn("Icon=%s\n" % rel.APP_ID, entry)
        self.assertTrue((folder / (rel.APP_ID + ".png")).is_file())
        self.assertIn('HOS_APP_ID "%s"' % rel.APP_ID, (ROOT / "host/posix/display_sdl.c").read_text(encoding="utf-8"))
        # (a person's start asks in windows, from a terminal too; a command line stays as it was given)
        self.assertEqual(self.said(folder, [], WAYLAND_DISPLAY="wayland-0"), "--output|user|")
        self.assertEqual(self.said(folder, [], DISPLAY=":0", HOS_HEADLESS="1"), "|")
        self.assertEqual(self.said(folder, []), "|")
        self.assertEqual(self.said(folder, ["build", "--game", "a b.nup"], DISPLAY=":0"), "build|--game|a b.nup|")

    @unittest.skipUnless(shutil.which("mksquashfs"), "no mksquashfs")
    def test_the_same_files_give_the_same_image(self):
        runtime = self.dir / "runtime"
        runtime.write_bytes(b"\x7fELF a stand-in runtime")
        made = [Path(rel.appimage(str(self.program), str(self.icon), str(self.dir / n), str(self.dir), str(runtime),
                                  LIBS))
                for n in ("one", "two")]
        self.assertEqual(made[0].read_bytes(), made[1].read_bytes())
        self.assertTrue(made[0].read_bytes().startswith(runtime.read_bytes() + b"hsqs"))
        self.assertTrue(os.access(made[0], os.X_OK))


if __name__ == "__main__":
    unittest.main()
