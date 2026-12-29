"""GitHub's issue forms (.github/ISSUE_TEMPLATE) and what counts on them: the crash window's link
(builder/crates/crash/src/names.rs), the Insert menu's Bug report (build-driver/src/bug_report.rs) and the triage script
(scripts/issue_triage.py) name forms by their files, fields by their ids and answers by their labels. GitHub passes over a
name it does not know without a word, so a renamed field would only show as reports that come in empty.

python -I -B tests/test_issue_forms.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FORMS = ROOT / ".github" / "ISSUE_TEMPLATE"
CRATES = ROOT / "builder" / "crates"
failures = []


def check(ok, what):
    if not ok:
        failures.append(what)


def form(path):
    """{id: {type, label, required, accept, options}} of a form's fields. The forms are plain YAML that a line reader
    takes apart (the checks have no YAML package): an item a line `  - type:`, its keys below."""
    fields = {}
    text = path.read_text(encoding="utf-8")
    check("\t" not in text, f"{path.name}: a tab, which YAML refuses")
    for item in text.split("\n  - type: ")[1:]:
        kind = item.split("\n", 1)[0].strip()
        if kind == "markdown":
            continue

        def key(name, item=item):
            m = re.search(rf"^ +{name}: (.+)$", item, flags=re.M)
            return m.group(1).strip().strip('"') if m else ""

        name = key("id")
        check(name and name not in fields, f"{path.name}: a {kind} without an id of its own ({name})")
        fields[name] = {"type": kind, "label": key("label"), "accept": key("accept"),
                        "required": re.search(r"^    validations:\n(?:      .+\n?)*?      required: true", item, flags=re.M) is not None,
                        "options": re.findall(r"^        - (?!label:)(.+)$", item, flags=re.M),
                        "boxes": item.count("- label: "), "ticked": item.count("          required: true")}
    labels = [f["label"] for f in fields.values()]
    check(len(set(labels)) == len(labels) and all(labels), f"{path.name}: two fields with one label, or one without")
    for f in fields.values():
        # (GitHub refuses the whole form for these two)
        check(not any(o.lower() in ("none", "yes", "no", "true", "false") for o in f["options"]), f"{path.name}: an option GitHub refuses")
        check(len(set(f["options"])) == len(f["options"]), f"{path.name}: an option twice")
    return fields


def main():
    config = (FORMS / "config.yml").read_text(encoding="utf-8")
    check("\nblank_issues_enabled: false\n" in config, "an issue can be opened without a form")
    forms = {p.name: form(p) for p in sorted(FORMS.glob("*.yml")) if p.name != "config.yml"}
    for name in forms:
        text = (FORMS / name).read_text(encoding="utf-8")
        for key in ("name", "description", "title", "labels", "body"):
            check(re.search(rf"^{key}:", text, flags=re.M), f"{name}: no {key}")
    # (what every problem needs, asked for by each form of one and sent by none without it)
    for name in ("1-crash.yml", "2-game-problem.yml", "3-setup-problem.yml"):
        for field in ("version", "gpu", "cpu", "os"):
            check(forms[name].get(field, {}).get("required"), f"{name}: {field} is not asked for")
    for name, field in (("1-crash.yml", "log"), ("2-game-problem.yml", "log"), ("3-setup-problem.yml", "files")):
        f = forms[name].get(field, {})
        check(f.get("type") == "upload" and f.get("required"), f"{name}: sent without a file in {field}")
        check(".txt" in f.get("accept", "") and ".zip" in f.get("accept", ""), f"{name}: {field} does not take a log or a zip")
    check(forms["1-crash.yml"]["report"]["required"], "a crash is sent without the crash window's report")
    for name, fields in forms.items():
        boxes = fields.get("checks", {})
        check(boxes.get("boxes") and boxes["boxes"] == boxes["ticked"], f"{name}: a box that may stay empty")

    # The program's links: the forms' files, the fields they fill
    project = (CRATES / "build-core" / "src" / "project.rs").read_text(encoding="utf-8")
    opened = dict(re.findall(r'pub const (\w+_FORM): &str = "([^"]+)";', project))
    check(opened == {"CRASH_FORM": "1-crash.yml", "GAME_FORM": "2-game-problem.yml"}, f"the program opens {opened}")
    names = (CRATES / "crash" / "src" / "names.rs").read_text(encoding="utf-8")
    link = names[names.index("pub fn issue_url("):]
    link = link[:link.index("\n}\n")]
    filled = re.findall(r'\("(\w+)", f\.\w+\)', link) + re.findall(r'"&(\w+)=\{\}"', link)
    check(sorted(filled) == ["cpu", "crash", "gpu", "os", "title", "version"], f"the crash window's link fills in {filled}")
    report = (CRATES / "build-driver" / "src" / "bug_report.rs").read_text(encoding="utf-8")
    code = report[:report.index("#[cfg(test)]")]
    menu = re.findall(r"&(\w+)=\{", code)
    check(sorted(menu) == ["cpu", "gpu", "os", "settings", "version", "where"], f"the Bug report's link fills in {menu}")
    check("field:" not in code, "the Bug report's link has Forgejo's field names")
    for file, ids in ((opened.get("CRASH_FORM"), filled), (opened.get("GAME_FORM"), menu)):
        for i in ids:
            # (text fields alone: a dropdown would take only one of its options to the letter)
            check(i == "title" or forms.get(file, {}).get(i, {}).get("type") in ("input", "textarea"),
                  f"{file} has no text field {i}, which a link fills")
    # (report.txt's headings are the form's labels, for a player who copies the answers by hand)
    labels = {f["label"] for f in forms["2-game-problem.yml"].values()}
    headings = set(re.findall(r"### ([\w ,.]+?)\\n", code)) - {"What this folder holds"}
    check(len(headings) >= 7 and headings <= labels, f"report.txt has headings the form does not: {headings - labels}")

    # The triage script reads the answers by the forms' labels
    triage = (ROOT / "scripts" / "issue_triage.py").read_text(encoding="utf-8")
    everything = {f["label"]: f for fields in forms.values() for f in fields.values()}
    for label in ("The idea", "Where it stopped", "The crash window's report", "What kind of problem", "TotK NS2E version",
                  "Graphics card and driver version", "CPU and RAM", "Operating system"):
        check(f'"{label}"' in triage and label in everything, f"the triage script and the forms disagree on {label!r}")
    for word in ("Graphics", "Low fps", "Saves"):
        check(f'"{word}"' in triage and any(o.startswith(word) for o in everything["What kind of problem"]["options"]),
              f"no kind of problem starts with {word}")

    # Links to the repository's own pages
    for p in FORMS.glob("*.yml"):
        for path in re.findall(r"totk-sw2-recomp/blob/main/([\w./-]+)", p.read_text(encoding="utf-8")):
            check((ROOT / path).is_file(), f"{p.name}: a link to {path}, which is not there")

    for f in failures:
        print("FAIL:", f)
    print("test_issue_forms:", "FAIL" if failures else f"{len(forms)} forms, the links and the triage script agree")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
