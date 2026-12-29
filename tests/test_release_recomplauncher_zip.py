"""The GitHub release's zips for RecompLauncher (scripts/release_github.py recomplauncher_zip; issue #15): the program and
recomplauncher.json at its top, the program by the name the manifest starts and builds with, executable, the same files
giving the same zip; the AppImage's tree and its start (issue 24); and the workflow publishes them all. A stand-in
program and runtime, no game file, no network. (The AppImage itself is made where mksquashfs is.)

python -I -B tests/test_release_recomplauncher_zip.py
"""
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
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
        folder = Path(rel.appdir(str(self.program), str(self.icon), str(self.dir / "AppDir")))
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
        made = [Path(rel.appimage(str(self.program), str(self.icon), str(self.dir / n), str(self.dir), str(runtime)))
                for n in ("one", "two")]
        self.assertEqual(made[0].read_bytes(), made[1].read_bytes())
        self.assertTrue(made[0].read_bytes().startswith(runtime.read_bytes() + b"hsqs"))
        self.assertTrue(os.access(made[0], os.X_OK))


if __name__ == "__main__":
    unittest.main()
