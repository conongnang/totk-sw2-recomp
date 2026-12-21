"""The GitHub release's zip for RecompLauncher (scripts/release_github.py recomplauncher_zip; issue #15): the program and
recomplauncher.json at its top, the program by the name the manifest starts and builds with, the same files giving the
same zip; and the workflow publishes it. A stand-in program, no game file, no network.

python -I -B tests/test_release_recomplauncher_zip.py
"""
import importlib.util
import json
from pathlib import Path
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

    def test_the_workflow_publishes_it(self):
        text = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertIn("RECOMPLAUNCHER: ${{ steps.build.outputs.recomplauncher }}", text)
        create = next(line for line in text.splitlines() if "gh release create" in line)
        self.assertIn('"$env:RECOMPLAUNCHER"', create)


if __name__ == "__main__":
    unittest.main()
