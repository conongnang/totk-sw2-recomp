"""Bring a TotK save into this port's profile, or take one out: the Switch 2 Edition reads the save data the Switch 1
game writes, and TotK Recomp (the Switch 1 port) and the emulators keep those same files, so a copy is all it takes.

    python -I scripts/totk_saves.py list   --profile DIR
    python -I scripts/totk_saves.py import --profile DIR --from DIR [--dry-run] [--force]
    python -I scripts/totk_saves.py export --profile DIR --to DIR   [--dry-run] [--force]

--profile is this port's profile folder: the one with profile.json and saves/ (a standalone play's is the `profile`
folder beside TotK-NS2E.exe; a RecompLauncher install passes its own with --profile). The port's save is
<profile>/saves/save/<USER_ID>/ (host/nn_applet.c's one user, host/nn_fs.c names the folder after it): option.sav,
slot_00 .. slot_05 (progress.sav, caption.sav), album, picturebook and the rest the game writes.

--from names the other side: the save folder itself (the one with option.sav and slot_NN folders), or a folder above it
that is searched for one, so any of these works:
  - TotK Recomp: its folder (where totk.exe is: its saves are in profile/save/<user id>/), or that save folder;
  - an emulator: its data folder (Eden and its forks: nand/user/save/0000000000000000/<user id>/0100F2C0115B6000/, the
    Switch 1 game's title id; Ryujinx-style: bis/user/save/<n>/0/), or that save folder;
  - a save from a console, unpacked by a save manager (JKSV and the like): the folder with option.sav in it.
When more than one save is found (two emulator users, two programs) the script lists them and stops: name the one.

The game keeps its last three saves in <profile>/saves/modstore/save-backup/<YYYYmmdd-HHMMSS>/ (host/save_backup.h):
`list` names them, and import --from one of them puts it back.

Import replaces the port's save whole, never merges: the port's save is first moved to
<profile>/save-backups/import-<YYYYmmdd-HHMMSS>/ and stays there. Export copies the port's save into --to (an empty
folder, or the save folder of the other program, which is backed up the same way into <--to>.backup-<stamp>). Close the
game first: the script refuses while longshot-game.exe or TotK-NS2E.exe (or an older Longshot.exe) runs (--force skips that check), and while the
port's save-work/ holds a save the game had not finished writing (start the game once and quit it; that finishes it).
Standard library only.
"""
import argparse
import datetime
import os
import shutil
import subprocess
import sys

# host/nn_applet.c user_uid: the one user the port plays as; its saves folder is named after it
USER_ID = "5a3c9e1f0b7d24680000000000000001"
# The files that mark a TotK save folder (the Switch 1 game and the Switch 2 Edition write the same)
MARKERS = ("option.sav", "slot_00")
# A TotK save is a few megabytes in all (progress.sav is about 2 MB): anything far larger is not one
MAX_SAVE_BYTES = 256 << 20
# How deep below --from a save folder is looked for (an emulator's nand/user/save/<0>/<user>/<title>/ is 6 down)
MAX_DEPTH = 8
GAME_PROCESSES = ("longshot-game.exe", "totk-ns2e.exe", "longshot.exe")


class Fail(Exception):
    pass


def is_save(folder):
    """Whether `folder` is a TotK save folder: option.sav or a slot_00 folder with progress.sav in it"""
    return os.path.isfile(os.path.join(folder, "option.sav")) or os.path.isfile(
        os.path.join(folder, "slot_00", "progress.sav"))


# Folders of older saves, never taken for the save itself: the game's own backups (host/save_backup.h; TotK Recomp's have
# the same name) and this script's
BACKUP_FOLDERS = ("save-backup", "save-backups")


def find_saves(top):
    """Every TotK save folder at or below `top`, nearest first; the inside of one found is not searched, nor is a folder
    of backups below `top` (name one of its backups, or the folder, to look there)"""
    found = []
    level = [os.path.abspath(top)]
    for _ in range(MAX_DEPTH + 1):
        nxt = []
        for d in level:
            if is_save(d):
                found.append(d)
                continue
            try:
                with os.scandir(d) as it:
                    for e in it:
                        if (e.is_dir(follow_symlinks=False) and not e.name.startswith(".")
                                and e.name not in BACKUP_FOLDERS):
                            nxt.append(e.path)
            except OSError:
                pass
        level = sorted(nxt)
        if not level:
            break
    return found


def size_of(folder):
    total = 0
    for root, _, files in os.walk(folder):
        for f in files:
            try:
                total += os.path.getsize(os.path.join(root, f))
            except OSError:
                pass
    return total


def describe(folder):
    """One line: the folder, its slots and the newest file's time"""
    slots = sorted(n for n in os.listdir(folder) if n.startswith("slot_") and os.path.isdir(os.path.join(folder, n)))
    newest = 0.0
    for root, _, files in os.walk(folder):
        for f in files:
            try:
                newest = max(newest, os.path.getmtime(os.path.join(root, f)))
            except OSError:
                pass
    when = datetime.datetime.fromtimestamp(newest).strftime("%Y-%m-%d %H:%M") if newest else "?"
    return f"{folder}  ({len(slots)} slots, newest file {when}, {size_of(folder) / 1048576:.1f} MB)"


def the_save(top):
    """The one save folder `top` names or holds, or Fail with what was found"""
    if not os.path.isdir(top):
        raise Fail(f"{top} is not a folder")
    found = find_saves(top)
    if not found:
        raise Fail(f"no TotK save (a folder with {' or '.join(MARKERS)}) in {top}")
    if len(found) > 1:
        lines = "\n  ".join(describe(f) for f in found)
        raise Fail(f"more than one save in {top}; name the one to use with --from:\n  {lines}")
    return found[0]


def port_save(profile):
    if not os.path.isfile(os.path.join(profile, "profile.json")) and not os.path.isdir(os.path.join(profile, "saves")):
        raise Fail(f"{profile} is not a profile folder (no profile.json, no saves/): give the folder with them")
    return os.path.join(profile, "saves", "save", USER_ID)


def check_quiet(profile, force):
    work = os.path.join(profile, "saves", "save-work")
    if os.path.isdir(work):
        for root, _, files in os.walk(work):
            if any(f.endswith(".journal") for f in files):
                raise Fail(f"{work} holds a save the game had not finished writing: start the game once and quit "
                           "it, then try again")
    if force or os.name != "nt":
        return
    try:
        out = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True, check=False).stdout
    except OSError:
        return
    running = sorted({line.split(",")[0].strip('"').lower() for line in out.splitlines() if line}
                     & set(GAME_PROCESSES))
    if running:
        raise Fail(f"the game runs ({', '.join(running)}): quit it first (--force skips this check)")


def stamp():
    return datetime.datetime.now().strftime("%Y%m%d-%H%M%S")


def copy_save(src, dst, dry):
    """`src` copied whole to `dst`, which must not exist: into a folder beside it first, then renamed in"""
    if size_of(src) > MAX_SAVE_BYTES:
        raise Fail(f"{src} holds {size_of(src) >> 20} MB: too much for a TotK save, not copied")
    if dry:
        return
    part = dst + ".copying"
    if os.path.exists(part):
        shutil.rmtree(part)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copytree(src, part)
    os.replace(part, dst)


def cmd_list(a):
    dst = port_save(a.profile)
    print("this port's save:", describe(dst) if os.path.isdir(dst) else f"{dst} (none yet)")
    for backups in (os.path.join(a.profile, "save-backups"),
                    os.path.join(a.profile, "saves", "modstore", "save-backup")):
        if os.path.isdir(backups):
            for n in sorted(os.listdir(backups)):
                print("backup:", os.path.join(backups, n))
    return 0


def cmd_import(a):
    dst = port_save(a.profile)
    src = the_save(a.source)
    if os.path.normcase(os.path.realpath(src)) == os.path.normcase(os.path.realpath(dst)):
        raise Fail("--from is this profile's own save")
    check_quiet(a.profile, a.force)
    print("from:", describe(src))
    print("to:  ", dst)
    backup = None
    if os.path.isdir(dst) and os.listdir(dst):
        backup = os.path.join(a.profile, "save-backups", f"import-{stamp()}")
        print("the port's save now is moved to", backup)
    if a.dry_run:
        print("(dry run: nothing copied)")
        return 0
    if backup:
        os.makedirs(os.path.dirname(backup), exist_ok=True)
        os.replace(dst, backup)
    elif os.path.isdir(dst):
        os.rmdir(dst)
    try:
        copy_save(src, dst, False)
    except BaseException:
        if backup and not os.path.exists(dst):
            os.replace(backup, dst)
        raise
    print("imported: start the game and choose Continue or Load")
    return 0


def cmd_export(a):
    src = port_save(a.profile)
    if not is_save(src):
        raise Fail(f"{src} has no save to export")
    check_quiet(a.profile, a.force)
    dst = os.path.abspath(a.to)
    if os.path.normcase(os.path.realpath(dst)) == os.path.normcase(os.path.realpath(src)):
        raise Fail("--to is this profile's own save")
    print("from:", describe(src))
    print("to:  ", dst)
    backup = None
    if os.path.isdir(dst) and os.listdir(dst):
        if not is_save(dst):
            raise Fail(f"{dst} is not empty and is no TotK save folder: give an empty folder or the other program's "
                       "save folder")
        backup = f"{dst}.backup-{stamp()}"
        print("the save there now is moved to", backup)
    if a.dry_run:
        print("(dry run: nothing copied)")
        return 0
    if backup:
        os.replace(dst, backup)
    elif os.path.isdir(dst):
        os.rmdir(dst)
    try:
        copy_save(src, dst, False)
    except BaseException:
        if backup and not os.path.exists(dst):
            os.replace(backup, dst)
        raise
    print("exported")
    return 0


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    for name in ("list", "import", "export"):
        s = sub.add_parser(name)
        s.add_argument("--profile", required=True, help="this port's profile folder (with profile.json and saves/)")
        if name == "import":
            s.add_argument("--from", dest="source", required=True, help="the save folder, or a folder above it")
        if name == "export":
            s.add_argument("--to", required=True, help="an empty folder, or the other program's save folder")
        if name != "list":
            s.add_argument("--dry-run", action="store_true")
            s.add_argument("--force", action="store_true", help="skip the running-game check")
    a = p.parse_args(argv)
    a.profile = os.path.abspath(a.profile)
    try:
        return {"list": cmd_list, "import": cmd_import, "export": cmd_export}[a.cmd](a)
    except Fail as e:
        print("totk_saves:", e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
