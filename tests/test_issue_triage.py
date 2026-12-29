"""scripts/issue_triage.py on made-up issues: what it finds in a log, a zip and a pasted report, what it asks for and what
it does not, and that nothing a stranger writes comes out of its comment as more than text. No network.

python -I -B tests/test_issue_triage.py
"""
import importlib.util
import io
import sys
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("issue_triage", ROOT / "scripts" / "issue_triage.py")
triage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(triage)

LOG = """vk: a line before the first
[hos host] longshot v0.7.0 (source 6b1d1c38)
[hos host] oe: output resolution 3840x2160
[hos host] mods: none in H:\\Games\\profile\\mods (a mod: <name>/romfs)
[hos host] report: gpu AMD Radeon RX 7900 XTX, AMD proprietary driver 26.12.1 (LLPC)
[hos host] report: cpu AMD Ryzen 7 5800X3D 8-Core Processor (16 threads), 32 GB
[hos host] report: os Windows 11 (build 26300)
[hos Main] map: Lookout Landing
[hos Main] map: Hebra South Summit Cave
"""
URL = "https://github.com/user-attachments/files/36970600/totk_ns2e_log.txt"
ZIP = "https://github.com/user-attachments/files/36532684/diagnostics-20261218T060146Z.zip"
CRASHED = "[hos Main] CRASH: exception 0xc0000005 (read 0x8) at longshot-game.exe+0x998ab68 in C:\\Users\\Ann Lee\\game\n"
# (the crash window's link up to v0.7.1, sent as it opened: issue 32)
OLD_LINK = """**Version:** v0.7.1 (source fef7878c)

**Kind:** Crash, freeze or black screen

**System:** AMD Ryzen 9 6900HX with Radeon Graphics (16 threads), Windows 11 (build 26200)

**Crash:** hos_fatal at longshot-game.exe+0x998ab68

**Report:** _Paste the report here, over this line (Ctrl+V: the crash window copied it)._
"""


def game_form(kind="Low fps or stutter", log=f"[totk_ns2e_log.txt]({URL})", media="_No response_"):
    return (f"### What kind of problem\n\n{kind}\n\n### What happened\n\nIt is slow.\n\n### totk_ns2e_log.txt\n\n{log}\n\n"
            f"### Screenshots or video\n\n{media}\n\n### TotK NS2E version\n\nv0.7.1\n\n### Graphics card and driver version\n\n"
            "RTX 5090\n\n### CPU and RAM\n\n9800X3D, 32 GB\n\n### Operating system\n\nWindows 11\n")


def zipped(**files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        for name, text in files.items():
            z.writestr("logs/" + name.replace("__", "."), text)
    return b.getvalue()


def look(body, title="Something", comments=(), files=None, newest="v0.7.1", others=()):
    files = {URL: LOG.encode()} if files is None else files
    return triage.look({"number": 7, "title": title, "body": body}, list(comments), files.get, newest, others)


class Triage(unittest.TestCase):
    def test_an_issue_sent_without_the_report_is_asked_for_it(self):
        r = look(OLD_LINK, "Game: TotK NS2E closed unexpectedly during the start")
        self.assertEqual((r["kind"], r["missing"]), ("crash", ["log", "report", "gpu"]))
        self.assertEqual(set(r["labels"]), {"crash", "needs-info"})
        self.assertIn("totk_ns2e_log.txt", r["comment"])
        self.assertIn("Report manually", r["comment"])
        self.assertNotIn("newest release", r["comment"])

    def test_the_log_says_what_the_form_got_wrong(self):
        r = look(game_form())
        self.assertEqual(r["missing"], [])
        self.assertEqual(r["facts"]["gpu"], "AMD Radeon RX 7900 XTX, AMD proprietary driver 26.12.1 (LLPC)")
        self.assertEqual(r["facts"]["map"], "Hebra South Summit Cave", "the last map")
        self.assertEqual(r["facts"]["mods"], "none")
        self.assertEqual(set(r["labels"]), {"performance", "gpu: amd", "old-version"})
        self.assertIn("this log is from another version", r["comment"])
        self.assertIn("releases/tag/v0.7.1", r["comment"])
        self.assertNotIn("we still need", r["comment"])

    def test_words_or_another_file_are_no_log(self):
        self.assertEqual(look(game_form(log="n/a"))["missing"], ["log"])
        self.assertEqual(look(game_form(), files={URL: b"hello"})["missing"], ["log"])
        self.assertEqual(look(game_form(), files={})["missing"], ["log"], "a file that can't be had")

    def test_wrong_graphics_need_a_picture(self):
        kind = "Graphics (something missing, black, flickering or the wrong colour)"
        self.assertEqual(look(game_form(kind))["missing"], ["picture"])
        shot = "![shot](https://github.com/user-attachments/assets/9963c0cb-8e95-49da-8c4f-3be43895002a)"
        self.assertEqual(look(game_form(kind, media=shot))["missing"], [])

    def test_an_answer_brings_what_was_missing(self):
        r = look(OLD_LINK, comments=["here: " + URL])
        self.assertEqual(r["missing"], [])
        # (the newest file counts: the first was from an older run)
        newer = URL.replace("36970600", "36970999")
        r = look(game_form(), comments=[newer], files={URL: LOG.encode(), newer: LOG.replace("v0.7.0", "v0.7.1").encode()})
        self.assertTrue(r["facts"]["version"].startswith("v0.7.1"))
        self.assertNotIn("old-version", r["labels"])

    def test_a_zip_is_read_and_a_broken_one_is_not(self):
        body = game_form(log=ZIP)
        r = look(body, files={ZIP: zipped(totk_ns2e_log__txt=LOG, build__txt="x")})
        self.assertEqual((r["missing"], r["facts"]["os"]), ([], "Windows 11 (build 26300)"))
        self.assertEqual(look(body, files={ZIP: b"PK\x03\x04broken"})["missing"], ["log"])

    def test_a_pasted_report_says_what_a_log_would(self):
        report = ("### The crash window's report\n\nTotK NS2E crash report, made by the window TotK NS2E shows after a crash.\n\n"
                  "Version: v0.7.1\nOperating system: CachyOS (Linux 7.3.4), KDE (wayland)\nGraphics card: Intel Arc B580, Mesa 26.3\n"
                  "CPU and RAM: not known\n### TotK NS2E version\n\nv0.7.1\n")
        r = look(report, files={})
        self.assertEqual(r["missing"], ["log", "cpu"])
        self.assertLessEqual({"crash", "linux", "gpu: intel"}, set(r["labels"]))

    def test_setup_problems_need_a_file_and_ideas_nothing(self):
        setup = "### Where it stopped\n\nBuilding the game\n\n### The setup's report\n\n{}\n\n" + game_form().split("video\n\n_No response_\n\n")[1]
        self.assertEqual(look(setup.format("_No response_"))["missing"], ["setup"])
        self.assertEqual(look(setup.format(ZIP), files={ZIP: zipped(a__txt="x")})["missing"], [])
        r = look("### The idea\n\nMore cheese.\n")
        self.assertEqual((r["comment"], r["labels"], r["missing"]), ("", [], []))
        r = look("Is there a Linux version?", "Linux version")
        self.assertEqual((r["comment"], r["labels"]), ("", []), "an issue no form made is left to a person")

    def test_the_same_crash_is_named(self):
        others = [(7, OLD_LINK), (30, "**Crash:** hos_fatal at longshot-game+0x998ab68"), (12, "at longshot-game.exe+0x1234567")]
        self.assertIn("The same place crashed in #30.", look(OLD_LINK, others=others)["comment"])
        self.assertIn("#30.", look(game_form(), files={URL: (LOG + CRASHED).encode()}, others=others)["comment"])

    def test_a_strangers_words_stay_words(self):
        evil = LOG.replace("AMD Radeon RX 7900 XTX", "`x` | [click](https://e.example) @everyone <img src=x>")
        c = look(game_form(), files={URL: (evil + CRASHED).encode()})["comment"]
        row = next(line for line in c.split("\n") if line.startswith("| Graphics card"))
        self.assertEqual((row.count("|"), row.count("`")), (3, 2), row)
        self.assertNotIn("Ann", c)
        self.assertNotIn("Lee", c)
        self.assertLess(len(triage.quoted("x" * 9000)), 170)
        # (only GitHub's own attachments are fetched)
        asked = []
        triage.look({"number": 7, "title": "", "body": "https://e.example/files/1/a.txt http://127.0.0.1/files/1/a.txt"}, [],
                    asked.append)
        self.assertEqual(asked, [])

    def test_every_label_and_question_has_its_words(self):
        self.assertTrue(all(len(c) == 6 and len(d) <= 100 for c, d in triage.LABELS.values()), "GitHub's limits")
        for k in ("log", "report", "setup", "picture", "gpu", "cpu", "os", "version"):
            self.assertIn(k, triage.ASK)


if __name__ == "__main__":
    sys.exit(unittest.main())
