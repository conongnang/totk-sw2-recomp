"""Read a new GitHub issue as a maintainer would first: is the log there, which version, which PC, what crashed.

.github/workflows/issue-triage.yml runs it when an issue is opened, and when its author edits it or answers. It downloads
the log the author attached, reads what the game wrote of itself there (its version, the graphics card, the CPU and RAM,
the system, the last map, the crash), and keeps one comment of its own on the issue, edited in place:
  - what the log says, in a table, so that nobody asks for what is there already;
  - what is still missing, each with where to find it, under the label needs-info; stale.yml closes an issue that keeps
    that label for three weeks, and an answer that brings what was missing opens it again;
  - that the version is not the newest one, and other issues with the same crash.
It labels by what it read (gpu: nvidia, linux, performance, ...), making a label the repository lacks. Ideas get no
comment, nor does anything the maintainers open.

    python -I scripts/issue_triage.py --issue 32 [--repo owner/name] [--answered] [--dry-run]

--answered: the issue's author wrote just now, so needs-info goes when nothing is missing. --dry-run prints and changes
nothing. The token is GH_TOKEN (the dry run of a public repository works without one). Standard library only.

Everything in an issue and in its files is a stranger's: files are read only from GitHub's own attachments, each to a
size, never written or run; what is quoted of them is one line in a code span, where no link, picture or @name works.
"""
import argparse
import io
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request
import zipfile

REPO = "conongnang/totk-sw2-recomp"
MARK = "<!-- issue-triage -->"
TEAM = ("OWNER", "MEMBER", "COLLABORATOR")
FILES_MAX = 4               # (attachments read of one issue, the newest first)
FILE_MAX = 26 << 20         # (GitHub takes 25 MB)
TEXT_MAX = 64 << 20         # (a log out of a zip)
ATTACHED = re.compile(r"https://github\.com/(?:user-attachments|[\w.-]+/[\w.-]+)/files/\d+/([\w.%+-]+)")
PICTURE = re.compile(r"https://github\.com/user-attachments/assets/[\w-]+|\.(?:png|jpe?g|gif|webp|mp4|mov|webm)\)|<img\s", re.I)

LABELS = {
    "needs-info": ("fbca04", "Waiting for the reporter: something we need is missing"),
    "old-version": ("d4c5f9", "Reported on a release that is not the newest"),
    "crash": ("b60205", "The game closed by itself"),
    "graphics": ("1d76db", "Something drawn wrong"),
    "performance": ("0e8a16", "Low fps or stutter"),
    "setup": ("5319e7", "The setup, the build or the first start"),
    "saves": ("c2e0c6", "Saves"),
    "linux": ("bfdadc", "Seen on Linux or SteamOS"),
    "gpu: nvidia": ("76b900", "Seen on an NVIDIA card"),
    "gpu: amd": ("ed1c24", "Seen on an AMD card"),
    "gpu: intel": ("0071c5", "Seen on an Intel card"),
}

LOGS = r"`builds\default\diagnostics\logs\`"
ASK = {
    "log": f"**The log, `totk_ns2e_log.txt`**, as a file. It is in the game's folder, in {LOGS}. If you started the game "
           "again since, take `totk_ns2e_log.1.txt`. Over 25 MB: zip it first.",
    "report": "**The crash window's report**: press *Report manually*, then Ctrl+V here. It is also saved in the game's "
              r"folder, in `builds\default\diagnostics\bug-reports\pending\`.",
    "setup": "**The setup's report**: in the error window press *Save report* and *Save diagnostics*, and drag both files "
             "here. If the setup never got that far, a screenshot of the error.",
    "picture": "**A screenshot or a short video** of what looks wrong.",
    "gpu": "**Your graphics card and its driver version.**",
    "cpu": "**Your CPU and how much RAM you have.**",
    "os": "**Your operating system** and its version.",
    "version": "**The version of TotK NS2E**: the Insert menu's top right, or the setup file's name.",
}


# What the issue says

def sections(body):
    """{heading: text} of a form's answers ("### Heading"), and of the lines "**Heading:** text" that the crash window
    wrote up to v0.7.1. The first of a name counts: a pasted report has headings of its own, after the form's."""
    out = {}
    body = body.replace("\r\n", "\n")
    parts = re.split(r"^### +(.+?) *$", body, flags=re.M)
    for name, text in zip(parts[1::2], parts[2::2]):
        out.setdefault(name.strip(), text.strip())
    for name, text in re.findall(r"^\*\*([^*\n]+):\*\* *(.+)$", body, flags=re.M):
        out.setdefault(name.strip(), text.strip())
    return {k: "" if v == "_No response_" else v for k, v in out.items()}


def kind_of(title, said):
    """crash, setup, game, idea, or "" for an issue no form made"""
    if "The idea" in said:
        return "idea"
    if "Where it stopped" in said:
        return "setup"
    if "The crash window's report" in said or said.get("Kind", "").startswith("Crash"):
        return "crash"
    if "What kind of problem" in said or title.strip() == "Game problem":
        return "game"
    return ""


# What the log says

def facts_of(text):
    """What a log, or the report the crash window makes of one, says of the run"""
    f = {}

    def last(key, pattern):
        found = re.findall(pattern, text, flags=re.M)
        if found and found[-1].strip() not in ("", "not known", "unknown"):
            f[key] = found[-1].strip()

    last("version", r"\] longshot (v?\S+(?: \(source \w+\))?)")
    last("gpu", r"\] report: gpu (.+)$")
    last("cpu", r"\] report: cpu (.+)$")
    last("os", r"\] report: os (.+)$")
    last("resolution", r"\] oe: output resolution (\d+x\d+)")
    last("map", r"\] map: (.+)$")
    for key, name in (("gpu", "Graphics card"), ("cpu", "CPU and RAM"), ("os", "Operating system"), ("version", "Version")):
        if key not in f and "TotK NS2E crash report" in text:
            last(key, rf"^{name}: (.+)$")
    mods = sorted(set(re.findall(r"\] mods: ((?!system/)[\w.-]+/[\w.-]+) [\w.+-]+: starts", text)))
    if mods:
        f["mods"] = ", ".join(mods[:8]) + (f" and {len(mods) - 8} more" if len(mods) > 8 else "")
    elif "] mods: none in " in text:
        f["mods"] = "none"
    trouble = re.search(r"^.*(?:FATAL:|CRASH:|device lost).*$", text, flags=re.M | re.I)
    if trouble:
        f["trouble"] = re.sub(r"^\[[^\]]*\] ", "", trouble.group(0).strip()[:500])
    return f


def is_log(text):
    return "] longshot " in text[:200_000] or "[hos " in text[:4000]


def crash_places(text):
    """The module offsets a report names as where it crashed: longshot-game.exe+0x998ab68. The same release is built from
    the same source on every PC, so two reports of one crash share them."""
    at = re.findall(r"(?:\bat |Crash(?::\*\*|:) .*?)((?:longshot-game(?:\.exe)?|longshot_vk\.dll)\+0x[0-9a-f]{4,})", text)
    return {a.replace(".exe", "") for a in at}


def texts_of(name, raw):
    """The texts in an attachment: itself, or a zip's logs and reports, read in memory"""
    if not raw.startswith(b"PK\x03\x04"):
        return [(name, raw.decode("utf-8", "replace"))]
    out = []
    try:
        with zipfile.ZipFile(io.BytesIO(raw)) as z:
            for i in z.infolist():
                base = i.filename.replace("\\", "/").rsplit("/", 1)[-1]
                if len(out) < 4 and re.fullmatch(r"totk_ns2e_log(\.\d)?\.txt|report.*\.txt|build-report\.json", base):
                    with z.open(i) as r:
                        out.append((base, r.read(TEXT_MAX).decode("utf-8", "replace")))
    except (zipfile.BadZipFile, NotImplementedError, RuntimeError, OSError, EOFError):
        pass    # (a broken or locked zip: nothing read, the file still counts as attached)
    # (this run's log before the run before's)
    return sorted(out, key=lambda t: t[0] != "totk_ns2e_log.txt")


# What is missing, and the comment

def number(version):
    m = re.search(r"v?(\d+)\.(\d+)\.(\d+)", version or "")
    return tuple(int(n) for n in m.groups()) if m else None


def look(issue, comments, fetch, newest="", others=()):
    """What to do about an issue: {"kind", "facts", "missing", "labels", "comment"}. `comments`: the author's; `fetch(url)`:
    a file's bytes or None; `others`: [(number, title and text)] of other issues."""
    said = sections(issue["body"] or "")
    kind = kind_of(issue["title"], said)
    text = "\n\n".join([issue["body"] or "", *comments])
    if kind == "idea":
        return {"kind": kind, "facts": {}, "missing": [], "labels": [], "comment": ""}

    # (the newest files first: an answer's log is the one that counts)
    files = [(m.group(0), urllib.parse.unquote(m.group(1))) for m in ATTACHED.finditer(text)]
    log, found, attached = False, {}, bool(files)
    for url, name in list(dict.fromkeys(reversed(files)))[:FILES_MAX]:
        if not re.search(r"\.(txt|log|zip|json)$", name, re.I):
            continue
        raw = fetch(url)
        for _, t in texts_of(name, raw) if raw else []:
            if is_log(t) or "TotK NS2E crash report" in t[:400]:
                log = log or is_log(t)
                found = {**facts_of(t), **found}
    pasted = "TotK NS2E crash report, made by the window" in text
    if pasted:
        found = {**facts_of(text), **found}

    def answer(*names):
        return next((said[n] for n in names if said.get(n)), "")

    told = {
        "version": answer("TotK NS2E version", "Version"),
        "gpu": answer("Graphics card and driver version", "Graphics card"),
        "cpu": answer("CPU and RAM", "CPU, RAM and operating system", "System"),
        "os": answer("Operating system", "CPU, RAM and operating system", "System"),
    }
    facts = {**{k: v for k, v in told.items() if v}, **found}
    topic = answer("What kind of problem")
    picture = bool(PICTURE.search(text))

    missing = []
    if kind == "crash":
        missing += [k for k, there in (("log", log), ("report", pasted or log)) if not there]
    elif kind == "game":
        missing += ["log"] if not log else []
        missing += ["picture"] if topic.startswith("Graphics") and not picture else []
    elif kind == "setup" and not attached and not picture:
        missing.append("setup")
    if kind:
        missing += [k for k in ("version", "gpu", "cpu", "os") if not facts.get(k)]

    labels = [kind] if kind in ("crash", "setup") else []
    labels += [name for word, name in (("Graphics", "graphics"), ("Low fps", "performance"), ("Saves", "saves"))
               if topic.startswith(word)]
    gpu = facts.get("gpu", "")
    labels += [name for words, name in ((r"nvidia|geforce|\b[rg]tx\b", "gpu: nvidia"), (r"\bamd\b|radeon|\brx ?\d{4}", "gpu: amd"),
                                        (r"intel|\barc\b", "gpu: intel")) if re.search(words, gpu, re.I)][:1]
    system = facts.get("os", "")
    if system and "windows" not in system.lower():
        labels.append("linux")
    old = bool(number(facts.get("version")) and number(newest) and number(facts["version"]) < number(newest))
    labels += ["old-version"] if old else []
    labels += ["needs-info"] if missing else []

    places = crash_places(text + "\n" + facts.get("trouble", ""))
    same = [n for n, t in others if n != issue["number"] and places & crash_places(t)] if places else []
    return {"kind": kind, "facts": facts, "missing": missing, "labels": labels,
            "comment": comment(facts if log or pasted else {}, told, missing, newest if old else "", same)}


def quoted(value, most=160):
    """A stranger's line as a code span: no link, picture, @name or table cell comes out of it; no home folder's name"""
    value = re.sub(r"(?i)(\b[a-z]:[\\/]+users[\\/]+|/home/)[^\\/\"']+", r"\1<user>", " ".join(value.split()))
    value = value.replace("`", "'").replace("|", "/")
    return f"`{value[:most].rstrip()}{'…' if len(value) > most else ''}`"


def comment(facts, told, missing, newest, same):
    """The comment's text; "" when there is nothing to say"""
    out = []
    if missing:
        out += ["Thank you for the report. To look into it we still need:", ""]
        out += [f"- {ASK[k]}" for k in missing]
        out += ["", "Add it in a comment here, or edit your issue. An issue without it closes after three weeks and "
                    "opens again when you add it.", ""]
    rows = [(name, facts[k]) for k, name in (("version", "Version"), ("gpu", "Graphics card"), ("cpu", "CPU and RAM"),
                                             ("os", "System"), ("resolution", "Output"), ("map", "Last map"), ("mods", "Mods"),
                                             ("trouble", "First sign of trouble")) if facts.get(k)]
    if rows:
        out += ["What the attached log or report says:", "", "| | |", "|---|---|", *[f"| {n} | {quoted(v)} |" for n, v in rows], ""]
        if number(told["version"]) and number(facts.get("version")) and number(told["version"]) != number(facts["version"]):
            out += [f"The issue names {quoted(told['version'], 40)}, but this log is from another version. Is it the right log?", ""]
    if newest:
        out += [f"The newest release is [{newest}](https://github.com/{REPO}/releases/tag/{newest}). Please try it and tell us "
                "whether the problem is still there. Run its setup file over your game: your saves and settings stay.", ""]
    if same:
        out += ["The same place crashed in " + ", ".join(f"#{n}" for n in same[:5]) + ".", ""]
    if not out:
        return ""
    return "\n".join([MARK, *out, "<sub>Written by a script that reads the attached files. A person reads the issue too.</sub>"])


# GitHub

class Hub:
    def __init__(self, repo, token, dry):
        self.repo, self.token, self.dry = repo, token, dry

    def call(self, method, path, data=None):
        if self.dry and method != "GET":
            print(f"would {method} {path} {json.dumps(data)[:300] if data else ''}")
            return {}
        r = urllib.request.Request(f"https://api.github.com/repos/{self.repo}{path}", method=method,
                                   data=json.dumps(data).encode() if data is not None else None)
        r.add_header("Accept", "application/vnd.github+json")
        r.add_header("User-Agent", "issue-triage")
        if self.token:
            r.add_header("Authorization", f"Bearer {self.token}")
        with urllib.request.urlopen(r, timeout=30) as a:
            return json.loads(a.read() or b"{}")

    def fetch(self, url):
        """An attachment's bytes, asked for without the token; None when it can't be had or is too long"""
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "issue-triage"}), timeout=60) as a:
                raw = a.read(FILE_MAX + 1)
            return raw if len(raw) <= FILE_MAX else None
        except (urllib.error.URLError, OSError) as e:
            print(f"not read: {url}: {e}")
            return None


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--issue", type=int, required=True)
    p.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY") or REPO)
    p.add_argument("--answered", action="store_true")
    p.add_argument("--dry-run", action="store_true")
    a = p.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    hub = Hub(a.repo, os.environ.get("GH_TOKEN", ""), a.dry_run)
    issue = hub.call("GET", f"/issues/{a.issue}")
    if "pull_request" in issue:
        return print("a pull request: nothing to do")
    if issue["author_association"] in TEAM and not a.dry_run:
        return print("the maintainers' own issue: nothing to do")
    every = hub.call("GET", f"/issues/{a.issue}/comments?per_page=100")
    author = issue["user"]["login"]
    ours = next((c for c in every if c["user"]["type"] == "Bot" and (c["body"] or "").startswith(MARK)), None)
    try:
        newest = hub.call("GET", "/releases/latest")["tag_name"]
    except urllib.error.HTTPError:
        newest = ""
    recent = hub.call("GET", "/issues?state=all&per_page=100")
    others = [(i["number"], f"{i['title']}\n{i['body'] or ''}") for i in recent if "pull_request" not in i]
    seen = look(issue, [c["body"] or "" for c in every if c["user"]["login"] == author], hub.fetch, newest, others)
    print(json.dumps({k: seen[k] for k in ("kind", "facts", "missing", "labels")}, indent=1, ensure_ascii=False))

    # (the labels: only its own two states are ever taken off, and needs-info only when the author has answered, since a
    # maintainer may have put it there for a question of their own)
    have = {label["name"] for label in issue["labels"]}
    add = [n for n in seen["labels"] if n not in have]
    if add:
        known = {label["name"] for label in hub.call("GET", "/labels?per_page=100")}
        for n in add:
            if n not in known:
                hub.call("POST", "/labels", {"name": n, "color": LABELS[n][0], "description": LABELS[n][1]})
        hub.call("POST", f"/issues/{a.issue}/labels", {"labels": add})
    gone = [n for n in ("needs-info", "old-version")
            if n in have and n not in seen["labels"] and (n != "needs-info" or a.answered)]
    for n in gone:
        hub.call("DELETE", f"/issues/{a.issue}/labels/{urllib.parse.quote(n)}")
    if "needs-info" in gone and issue["state"] == "closed" and issue.get("state_reason") == "not_planned":
        hub.call("PATCH", f"/issues/{a.issue}", {"state": "open"})

    if seen["comment"] and not ours:
        hub.call("POST", f"/issues/{a.issue}/comments", {"body": seen["comment"]})
    elif seen["comment"] and ours["body"] != seen["comment"]:
        hub.call("PATCH", f"/issues/comments/{ours['id']}", {"body": seen["comment"]})
    if a.dry_run:
        print("\n" + (seen["comment"] or "(no comment)"))


if __name__ == "__main__":
    sys.exit(main())
