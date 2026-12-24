"""Game-free checks of scripts/totk_saves.py, which brings a TotK save (TotK Recomp's, an emulator's, a console's) into
this port's profile and takes one out: the save is found in each program's layout, a folder with two saves is refused,
the port's save is moved to a backup before an import replaces it, and a save the game had not finished writing stops
an import. The saves here are made-up files, never a game's.

Run with: python -I tests/test_totk_saves.py
"""
from pathlib import Path
import contextlib
import io
import shutil
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import totk_saves  # noqa: E402


def make_save(folder, tag):
    """A made-up TotK save folder: option.sav, two slots, an album folder"""
    folder.mkdir(parents=True)
    (folder / "option.sav").write_bytes(b"opt-" + tag)
    for n in ("slot_00", "slot_05"):
        (folder / n).mkdir()
        (folder / n / "progress.sav").write_bytes(b"prog-" + tag)
        (folder / n / "caption.sav").write_bytes(b"cap-" + tag)
    (folder / "album").mkdir()
    (folder / "album" / "a.jpg").write_bytes(b"pic-" + tag)


def run(*argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = totk_saves.main(list(argv))
    return code, out.getvalue() + err.getvalue()


class TotkSavesTests(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix="totk-saves-"))
        self.profile = self.dir / "profile"
        (self.profile / "saves").mkdir(parents=True)
        (self.profile / "profile.json").write_text('{"v": 1, "name": "test"}', encoding="utf-8")
        self.port = self.profile / "saves" / "save" / totk_saves.USER_ID

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def test_layouts_are_found(self):
        recomp = self.dir / "TotK Recomp"
        make_save(recomp / "profile" / "save" / ("ab" * 16), b"recomp")
        (recomp / "totk.exe").write_bytes(b"")
        self.assertEqual(Path(totk_saves.the_save(str(recomp))).parent.name, "save")
        eden = self.dir / "eden"
        make_save(eden / "nand" / "user" / "save" / ("0" * 16) / ("cd" * 16) / "0100F2C0115B6000", b"eden")
        self.assertEqual(Path(totk_saves.the_save(str(eden))).name, "0100F2C0115B6000")
        console = self.dir / "jksv"
        make_save(console, b"console")
        self.assertEqual(Path(totk_saves.the_save(str(console))), console.resolve())
        # (two saves under one folder: refused, both named)
        with self.assertRaises(totk_saves.Fail) as e:
            totk_saves.the_save(str(self.dir))
        self.assertIn("more than one save", str(e.exception))
        with self.assertRaises(totk_saves.Fail):
            totk_saves.the_save(str(self.profile))

    def test_the_games_backups_are_no_second_save_and_can_be_put_back(self):
        make_save(self.port, b"now")
        backups = self.profile / "saves" / "modstore" / "save-backup"
        make_save(backups / "20261224-101500", b"older")
        make_save(backups / "20261224-103000", b"now")
        make_save(self.profile / "save-backups" / "import-20261201-000000", b"import")
        # (the whole program's folder given as another one's: its save, not its backups)
        self.assertEqual(Path(totk_saves.the_save(str(self.profile))), self.port)
        code, said = run("list", "--profile", str(self.profile))
        self.assertEqual(code, 0, said)
        self.assertEqual(said.count("backup:"), 3, said)
        code, said = run("import", "--profile", str(self.profile), "--from", str(backups / "20261224-101500"), "--force")
        self.assertEqual(code, 0, said)
        self.assertEqual((self.port / "option.sav").read_bytes(), b"opt-older")
        self.assertEqual((backups / "20261224-101500" / "option.sav").read_bytes(), b"opt-older", "the backup stays")

    def test_import_backs_up_and_replaces_whole(self):
        make_save(self.port, b"port")
        (self.port / "slot_03").mkdir()
        (self.port / "slot_03" / "progress.sav").write_bytes(b"only-port")
        src = self.dir / "src"
        make_save(src, b"new")
        code, said = run("import", "--profile", str(self.profile), "--from", str(src), "--dry-run", "--force")
        self.assertEqual(code, 0, said)
        self.assertEqual((self.port / "option.sav").read_bytes(), b"opt-port", "a dry run copies nothing")
        code, said = run("import", "--profile", str(self.profile), "--from", str(src), "--force")
        self.assertEqual(code, 0, said)
        self.assertEqual((self.port / "slot_05" / "progress.sav").read_bytes(), b"prog-new")
        self.assertFalse((self.port / "slot_03").exists(), "replaced whole, never merged")
        backups = list((self.profile / "save-backups").iterdir())
        self.assertEqual(len(backups), 1)
        self.assertEqual((backups[0] / "slot_03" / "progress.sav").read_bytes(), b"only-port")
        self.assertEqual((src / "option.sav").read_bytes(), b"opt-new", "the source left as it was")

    def test_import_into_an_empty_profile_and_export(self):
        src = self.dir / "src"
        make_save(src, b"new")
        code, said = run("import", "--profile", str(self.profile), "--from", str(src), "--force")
        self.assertEqual(code, 0, said)
        self.assertFalse((self.profile / "save-backups").exists(), "nothing to back up")
        out = self.dir / "out"
        code, said = run("export", "--profile", str(self.profile), "--to", str(out), "--force")
        self.assertEqual(code, 0, said)
        self.assertEqual((out / "album" / "a.jpg").read_bytes(), b"pic-new")
        # (exported again over it: the copy there is backed up beside it)
        code, said = run("export", "--profile", str(self.profile), "--to", str(out), "--force")
        self.assertEqual(code, 0, said)
        self.assertEqual(len([p for p in self.dir.iterdir() if p.name.startswith("out.backup-")]), 1)

    def test_an_export_that_fails_puts_the_other_save_back(self):
        make_save(self.port, b"port")
        out = self.dir / "out"
        make_save(out, b"other")

        def full_disk(src, dst, dry):
            raise OSError("no space")
        copy, totk_saves.copy_save = totk_saves.copy_save, full_disk
        try:
            with self.assertRaises(OSError):
                run("export", "--profile", str(self.profile), "--to", str(out), "--force")
        finally:
            totk_saves.copy_save = copy
        self.assertEqual((out / "option.sav").read_bytes(), b"opt-other")
        self.assertEqual([p.name for p in self.dir.iterdir() if p.name.startswith("out.backup-")], [])
        # (the port's own save as --to: refused, not moved away)
        code, said = run("export", "--profile", str(self.profile), "--to", str(self.port), "--force")
        self.assertEqual(code, 1, said)
        self.assertEqual((self.port / "option.sav").read_bytes(), b"opt-port")

    def test_an_unfinished_write_stops_an_import(self):
        make_save(self.port, b"port")
        work = self.profile / "saves" / "save-work"
        work.mkdir()
        (work / "x.journal").write_bytes(b"j")
        src = self.dir / "src"
        make_save(src, b"new")
        code, said = run("import", "--profile", str(self.profile), "--from", str(src), "--force")
        self.assertEqual(code, 1)
        self.assertIn("had not finished writing", said)
        self.assertEqual((self.port / "option.sav").read_bytes(), b"opt-port", "nothing touched")


if __name__ == "__main__":
    unittest.main()
