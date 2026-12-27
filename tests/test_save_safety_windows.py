"""A save that fails costs only itself, on Windows with real folders (host/nn_fs.c and host/save_backup.h, without a game).

The nn::fs functions the game calls are built into a DLL (tests/test_fs_save_commit.py's stand-ins), and each case runs in
a process of its own, on made-up saves under a temporary folder. A full disk is the write that fails: WriteFile stops
after a number of bytes with ERROR_DISK_FULL, in the files whose path holds a given text. Another program is a second
handle on the file, opened to share nothing. A stop in the middle is the process ended at a given write.

in-place: the work copy cannot be made (a junction in the save folder), so the game writes the player's own files.
- the file is cut to 0 and the write after it fails: the earlier save is back at the close, through every name of it;
- no room for the copy of the earlier save: the change is refused and the file left as it is, and goes through once there
  is room;
- the file cannot be put back (another program has it): the copy stays in save-work, changes are refused, and it goes
  back at the next open that finds the file free; a file another program put there instead is left alone;
- while a copy may have to go back, its file is not removed, renamed or replaced by the game;
- the process ended between the cut and the write: the earlier save is in save-work, named after its file, and later
  runs never write over it.

backup: the last three saves are kept in modstore/save-backup.
- five saves leave the newest three, each a whole save folder; a save of the options alone makes none; folders a player
  named stay, and so do more old backups than one listing holds only until the next save; a clock that went back does not
  make the new backup the first to go; HOS_SAVE_BACKUPS=0 keeps none;
- a full disk, a file another program holds, an old backup in use: the save itself works, what cannot be done is logged,
  no backup is left half made or half deleted, and the next save's backup works;
- a save while the backup before it is copied is not held up, even by a disk that never answers, and no backup holds files
  of two saves, also after a Commit that failed half way; a quick save's copy of the slot can be read meanwhile;
- the process ended in the middle of a copy leaves no folder with a backup's name; the close waits for a copy;
- none is made, or finished, once the game writes the save folder itself.

commit: one that fails (a full disk, a file another program holds) is said in the log, a few times and not at each of the
game's tries, and so is the one that goes through; a slot whose Commit was ended by the next one counts as written, as
quick save must find it.

mount: a file of the last run's work copy that another program has open for a moment does not cost the game its save, nor
does one held for good: this run's copy goes beside it, and the next run removes both.

close: the window closed between two of a save's files, none of them open: the close waits for the rest and the Commit.

python -I -B tests/test_save_safety_windows.py [--cc CC] [--source host/nn_fs.c] [--case NAME]
"""
import argparse
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves this folder off the path)
import test_fs_save_commit as base   # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
RUN_ALL_SKIP = {"linux": "the failures are Windows' own (tests/test_fs_save_commit.py has Linux's)"}
ROOT = Path(__file__).resolve().parents[1]
ERROR, UID = base.ERROR, base.UID

HOOKS = r'''
#include <windows.h>
BOOL test_WriteFile(HANDLE h, LPCVOID p, DWORD n, LPDWORD put, LPOVERLAPPED ov);
#define WriteFile test_WriteFile
BOOL test_ReadFile(HANDLE h, LPVOID p, DWORD n, LPDWORD got, LPOVERLAPPED ov);
#define ReadFile test_ReadFile
HANDLE test_CreateFileW(LPCWSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD f, HANDLE t);
#undef CreateFileW
#define CreateFileW test_CreateFileW
BOOL test_GetDiskFreeSpaceExW(LPCWSTR dir, PULARGE_INTEGER room, PULARGE_INTEGER all, PULARGE_INTEGER total);
#define GetDiskFreeSpaceExW test_GetDiskFreeSpaceExW
'''
HOOKS_C = r'''
#include <windows.h>
#include <string.h>
#include <stdio.h>
long long test_room = -1;    /* bytes the disk has left, -1: enough */
char test_room_in[128];      /* for the files whose path holds this text */
int test_end_at = -1;        /* the process ends at the write to such a file with this many before it */
volatile int test_hold, test_held;   /* the copier's read, or making, of a file whose path holds test_hold_in waits, and says so */
DWORD test_game_thread;      /* (whose own reads go on) */
char test_hold_in[128];
int test_little_room;
BOOL test_GetDiskFreeSpaceExW(LPCWSTR dir, PULARGE_INTEGER room, PULARGE_INTEGER all, PULARGE_INTEGER total) {
    const BOOL ok = GetDiskFreeSpaceExW(dir, room, all, total);
    room->QuadPart = test_little_room ? 100ull << 20 : 1ull << 40;
    return ok;
}
HANDLE test_CreateFileW(LPCWSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD f, HANDLE t) {
    char path[2048] = "";
    WideCharToMultiByte(CP_UTF8, 0, p, -1, path, sizeof path, NULL, NULL);
    if (test_hold && how == CREATE_NEW && GetCurrentThreadId() != test_game_thread && strstr(path, test_hold_in))
        for (test_held = 1; test_hold;) Sleep(1);
    return CreateFileW(p, a, s, sa, how, f, t);
}
BOOL test_ReadFile(HANDLE h, LPVOID p, DWORD n, LPDWORD got, LPOVERLAPPED ov) {
    char path[2048] = "";
    if (test_hold && GetCurrentThreadId() != test_game_thread) {
        GetFinalPathNameByHandleA(h, path, sizeof path, 0);
        if (strstr(path, test_hold_in)) for (test_held = 1; test_hold;) Sleep(1);
    }
    return ReadFile(h, p, n, got, ov);
}
BOOL test_WriteFile(HANDLE h, LPCVOID p, DWORD n, LPDWORD put, LPOVERLAPPED ov) {
    char path[2048] = "";
    if (test_room < 0 && test_end_at < 0) return WriteFile(h, p, n, put, ov);
    GetFinalPathNameByHandleA(h, path, sizeof path, 0);
    if (!strstr(path, test_room_in)) return WriteFile(h, p, n, put, ov);
    if (test_end_at >= 0 && !test_end_at--) TerminateProcess(GetCurrentProcess(), 86);
    if (test_room < 0 || n <= test_room) {
        if (test_room >= 0) test_room -= n;
        return WriteFile(h, p, n, put, ov);
    }
    WriteFile(h, p, (DWORD)test_room, put, ov);
    test_room = 0;
    SetLastError(ERROR_DISK_FULL);
    return FALSE;
}
'''


class Fs(base.Fs):
    def full(self, room, fn, where=""):
        """fn() with this much room left on the disk (for the files whose path holds `where`)"""
        left = ctypes.c_longlong.in_dll(self.lib, "test_room")
        (ctypes.c_char * 128).in_dll(self.lib, "test_room_in").value = where.encode()
        left.value = room
        try:
            return fn()
        finally:
            left.value = -1

    def kept(self):
        return sorted(p.name for p in self.w.parent.glob("*.kept"))

    def read(self, handle, n):
        assert self.call("read", handle, 0, 8192, n) == 0
        return bytes(self.guest[8192:8192 + n])


def alone(path):
    """Another program's handle on path that shares nothing; its close"""
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.CreateFileW.restype = ctypes.c_void_p
    k.CreateFileW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32,
                              ctypes.c_uint32, ctypes.c_void_p]
    k.CloseHandle.argtypes = [ctypes.c_void_p]
    h = k.CreateFileW(str(path), 0x80000000, 0, None, 3, 0, None)
    assert h not in (None, ctypes.c_void_p(-1).value), "could not hold %s (%d)" % (path, ctypes.get_last_error())
    return lambda: k.CloseHandle(h)


OLD = b"the earlier save" * 6000   # (more than one of the copy's 64 KB blocks)


def in_place(lib, root):
    """A save the game writes in place: a junction in its folder keeps the work copy from being made"""
    f = Fs(lib, root)
    (f.c / "slot_01").mkdir()
    (f.c / "slot_01/progress.sav").write_bytes(OLD)
    (root / "elsewhere").mkdir()
    import _winapi   # (Windows' Python alone has it)
    _winapi.CreateJunction(str(root / "elsewhere"), str(f.c / "linked"))
    f.mount()
    assert "using the committed folder" in f.text()
    return f


def failed_save(f, h, room=16):
    """As the game saves: the file cut to 0, then written, with room for `room` bytes of it"""
    assert f.call("resize", h, 0) == 0
    assert f.full(room, lambda: f.write(h, b"N" * 64), "progress.sav") == ERROR


def case_in_place_failed_write(lib, root):
    f = in_place(lib, root)
    progress = f.c / "slot_01/progress.sav"
    os.link(progress, f.c / "slot_01/again.sav")
    reader = f.open("slot_01/progress.sav", 1)
    h = f.open("slot_01/progress.sav")
    failed_save(f, h)
    f.close(h)
    assert progress.read_bytes() == OLD, "a failed in-place save lost the save before it"
    assert os.path.samefile(progress, f.c / "slot_01/again.sav")
    assert f.read(reader, 1000) == OLD[:1000]
    f.close(reader)
    assert f.kept() == []
    # (two handles, an unmount between their closes)
    a, b = f.open("slot_01/progress.sav"), f.open("slot_01/progress.sav")
    failed_save(f, a)
    f.close(a)
    f.unmount()
    f.close(b)
    assert progress.read_bytes() == OLD and f.kept() == []
    # (a save that works stays, and leaves nothing behind)
    f.mount()
    h = f.open("slot_01/progress.sav")
    assert f.call("resize", h, 0) == 0 and f.write(h, b"new") == 0
    f.close(h)
    assert f.commit() == 0
    assert progress.read_bytes() == b"new" and f.kept() == []


def case_in_place_no_room(lib, root):
    f = in_place(lib, root)
    progress = f.c / "slot_01/progress.sav"
    for _ in range(2):   # (the game tries again at once)
        h = f.open("slot_01/progress.sav")
        assert f.full(16, lambda: f.call("resize", h, 0), ".kept") == ERROR
        assert f.full(16, lambda: f.write(h, b"N"), ".kept") == ERROR
        f.close(h)
        assert progress.read_bytes() == OLD and f.kept() == []
    h = f.open("slot_01/progress.sav")
    assert f.call("resize", h, 0) == 0 and f.write(h, b"new") == 0
    f.close(h)
    assert progress.read_bytes() == b"new" and f.kept() == []


def case_in_place_put_back(lib, root):
    f = in_place(lib, root)
    progress = f.c / "slot_01/progress.sav"
    # (no room to write it back either: the copy is moved into its place)
    h = f.open("slot_01/progress.sav")
    failed_save(f, h)
    f.full(0, lambda: f.close(h), "progress.sav")
    assert progress.read_bytes() == OLD and f.kept() == []
    # (nothing of the game's takes the file away meanwhile)
    f.create("slot_01/other.sav")
    h = f.open("slot_01/progress.sav")
    failed_save(f, h)
    assert f.call("delete", f.path("slot_01/progress.sav")) != 0
    assert f.call("rename", f.path("slot_01/progress.sav"), f.path("slot_01/moved.sav", 2048)) != 0
    assert f.call("rename", f.path("slot_01/other.sav"), f.path("slot_01/progress.sav", 2048)) != 0
    assert f.call("rmtree", f.path("slot_01")) != 0
    f.close(h)
    assert progress.read_bytes() == OLD and f.kept() == []
    # (another program put a file of its own there: it stays, and so does the copy)
    os.link(progress, f.root / "hold.sav")   # (a file with two names is not replaced by a rename)
    h = f.open("slot_01/progress.sav")
    failed_save(f, h)
    moved = f.root / "theirs.sav"
    moved.write_bytes(b"theirs")
    # (the game's handle shares no delete, so the other program can only come after the close; the copy did not go back at
    #  the close, as the disk was full)
    f.full(0, lambda: f.close(h), "progress.sav")
    # (put back at the next open that finds room and the file free)
    copy = f.w.parent / f.kept()[0]
    assert copy.name == UID + ".slot_01-progress.sav.0.kept" and copy.read_bytes() == OLD
    release = alone(progress)
    h = f.path("slot_01/other.sav")
    assert f.call("open", 1024, h, 1) == 0
    f.close(ctypes.c_uint64.from_buffer(f.guest, 1024).value)
    assert f.kept(), "the copy went away while the file could not be written"
    release()
    os.unlink(f.root / "hold.sav")
    h = f.open("slot_01/progress.sav", 1)
    assert f.read(h, 1000) == OLD[:1000]
    f.close(h)
    assert progress.read_bytes() == OLD and f.kept() == []
    # (and replaced before the next open)
    os.link(progress, f.root / "hold.sav")
    h = f.open("slot_01/progress.sav")
    failed_save(f, h)
    f.full(0, lambda: f.close(h), "progress.sav")
    os.replace(moved, progress)
    h = f.open("slot_01/progress.sav", 1)
    assert f.read(h, 6) == b"theirs"
    f.close(h)
    assert progress.read_bytes() == b"theirs" and copy.read_bytes() == OLD


def case_in_place_stopped(lib, root):
    if (root / "save").exists():   # (the run after the one that ended)
        f = Fs(lib, root)
        copy = f.w.parent / (UID + ".slot_01-progress.sav.0.kept")
        assert (f.c / "slot_01/progress.sav").read_bytes() == b"" and copy.read_bytes() == OLD
        f.mount()
        h = f.open("slot_01/progress.sav")
        assert f.call("resize", h, 0) == 0 and f.write(h, b"new") == 0
        assert len(f.kept()) == 2
        f.close(h)
        assert copy.read_bytes() == OLD and len(f.kept()) == 1, "an earlier run's copy was touched"
        return
    f = in_place(lib, root)
    h = f.open("slot_01/progress.sav")
    assert f.call("resize", h, 0) == 0
    (ctypes.c_char * 128).in_dll(lib, "test_room_in").value = b"progress.sav"
    ctypes.c_int.in_dll(lib, "test_end_at").value = 0
    f.write(h, b"new")


class Backups(Fs):
    """A save with two slots, its backups looked at once the copier is done"""
    def __init__(self, lib, root):
        super().__init__(lib, root)
        self.dir = root / "modstore" / "save-backup"
        if not (self.c / "option.sav").exists():
            (self.c / "album").mkdir()
            (self.c / "album/a.jpg").write_bytes(b"picture")
            (self.c / "option.sav").write_bytes(b"options")
        self.mount()

    def int(self, name):
        return ctypes.c_int.in_dll(self.lib, name)

    def save(self, n):
        """As the game saves a slot: three files, one Commit"""
        for name in ("caption.sav", "footprint.sav", "progress.sav"):
            self.replace("slot_0%d/%s" % (n % 2, name), b"%d" % n * 100000)
        assert self.commit() == 0, "the save itself failed"
        assert self.of(self.c) == n
        self.clean()

    def of(self, folder):
        """Which save the folder is; it must be a whole one, each slot's files of one save"""
        slots = {}
        for p in folder.glob("slot_0*/*.sav"):
            data = p.read_bytes()
            n = data[:len(data) // 100000]
            assert data == n * 100000, "%s is torn" % p
            slots.setdefault(p.parent.name, []).append(int(n))
        assert all(len(v) == 3 and len(set(v)) == 1 for v in slots.values()), "files of two saves in %s: %s" % (folder, slots)
        assert (folder / "album/a.jpg").read_bytes() == b"picture" and (folder / "option.sav").exists()
        assert not list(folder.glob("*.longshot-new"))
        return max(v[0] for v in slots.values())

    def wait(self):
        end = time.monotonic() + 30
        while self.lib.test_backup_running():
            assert time.monotonic() < end, "the copier did not end:\n" + self.text()
            time.sleep(0.002)

    def names(self):
        return sorted(p.name for p in self.dir.iterdir()) if self.dir.exists() else []

    def kept_saves(self):
        self.wait()
        return [self.of(self.dir / n) for n in self.names() if n[0] == "2" and not n.endswith("mine")]


def case_backup_rotation(lib, root):
    f = Backups(lib, root)
    f.replace("option.sav", b"changed")
    assert f.commit() == 0 and f.kept_saves() == [], "the options alone made a backup"
    f.save(1)
    assert f.kept_saves() == [1], f.text()
    # (a player's own folders, and a restored archive of old backups)
    for name in ("1-before-the-castle", "20200101-000000-mine", "20201301-000000", "20200101-000000 - Copy", "20200101-000000-12"):
        (f.dir / name).mkdir()
        (f.dir / name / "note.txt").write_bytes(b"mine")
    mine = {"1-before-the-castle", "20200101-000000-mine", "20201301-000000", "20200101-000000 - Copy", "20200101-000000-12"}
    for i in range(1, 80):
        (f.dir / ("20200102-000000-%03d" % i)).mkdir()
    f.save(2)
    f.wait()
    left = [n for n in f.names() if n not in mine]
    assert len(left) == 3 and set(f.names()) >= mine, f.names()
    assert left[0] == "20200102-000000-079" and [f.of(f.dir / n) for n in left[1:]] == [1, 2]
    for n in (3, 4, 5):   # (within a second: numbered)
        f.save(n)
        f.wait()
    left = [n for n in f.names() if n not in mine]
    assert [f.of(f.dir / n) for n in left] == [3, 4, 5], left
    # (the clock went back: the newest backup is dated ahead, past its 999th)
    os.rename(f.dir / left[2], f.dir / "20990101-000000-999")
    f.save(6)
    f.wait()
    f.save(7)
    f.wait()
    left = {n: f.of(f.dir / n) for n in f.names() if n not in mine}
    assert left == {"20990101-000000-999": 5, "20990101-000000-1000": 6, "20990101-000000-1001": 7}, left
    assert all((f.dir / n / "note.txt").read_bytes() == b"mine" for n in mine)


def case_backup_off(lib, root):
    f = Backups(lib, root)
    f.save(1)
    assert f.kept_saves() == [] and not f.dir.exists()


def case_backup_failures(lib, root):
    f = Backups(lib, root)
    for n in (1, 2, 3):
        f.save(n)
        assert f.kept_saves()[-1] == n
    # (the disk full in the middle of a copy)
    def full():
        f.save(4)
        return f.kept_saves()
    assert f.full(250000, full, "save-backup") == [1, 2, 3]
    assert len(f.names()) == 3 and "the backups before it stay" in f.text()
    f.int("test_little_room").value = 1
    f.save(5)
    assert f.kept_saves() == [1, 2, 3] and "less than 256 MB free" in f.text()
    f.int("test_little_room").value = 0
    # (a file of the save another program holds)
    release = alone(f.c / "option.sav")
    f.save(6)
    assert f.kept_saves() == [1, 2, 3] and len(f.names()) == 3
    release()
    # (the oldest backup in use: left whole, gone at the next save)
    release = alone(f.dir / f.names()[0] / "slot_01/progress.sav")
    f.save(7)
    f.wait()
    release()
    assert f.kept_saves() == [1, 2, 3, 7] and "could not be removed" in f.text()
    f.save(8)
    assert f.kept_saves() == [3, 7, 8] and len(f.names()) == 3


def hold(f, where):
    """The copier stopped in a read of a file whose path holds `where`; its release"""
    (ctypes.c_char * 128).in_dll(f.lib, "test_hold_in").value = where.encode()
    ctypes.c_uint32.in_dll(f.lib, "test_game_thread").value = threading.get_native_id()
    f.int("test_held").value = 0
    f.int("test_hold").value = 1

    def held():
        end = time.monotonic() + 20
        while not f.int("test_held").value:
            assert time.monotonic() < end, "the copier did not start"
            time.sleep(0.001)

    def release():
        f.int("test_hold").value = 0
    return held, release


def case_backup_during_saves(lib, root):
    f = Backups(lib, root)
    # a copier that hears nothing (a virus scanner has its new file): the next save goes on without it
    held, release = hold(f, "copying.tmp\\slot_01\\footprint")
    f.save(1)
    held()
    start = time.monotonic()
    f.save(3)
    assert time.monotonic() - start < 2, "the save waited for the copier"
    # what a quick save does after its commit: the slot's folder read
    slot, folder = ctypes.create_string_buffer(64), ctypes.create_string_buffer(1100)
    lib.hos_fs_save_commits.argtypes = [ctypes.c_char_p, ctypes.c_size_t] * 2
    assert lib.hos_fs_save_commits(slot, 64, folder, 1100) == 2 and slot.value == b"slot_01"
    assert Path(os.fsdecode(folder.value), "footprint.sav").read_bytes() == b"3" * 100000
    release()
    assert f.kept_saves() == [3], "the cut copy of save 1 was kept, or save 3 has no backup"
    # one that hears nothing in the middle of a read of the save: Windows will not replace the file, so the Commit fails,
    # its journal waits, and the game's next one ends it
    held, release = hold(f, "\\save\\" + UID + "\\slot_01\\footprint")
    f.save(5)
    held()
    f.replace("slot_01/footprint.sav", b"7" * 100000)
    f.replace("slot_01/caption.sav", b"7" * 100000)
    f.replace("slot_01/progress.sav", b"7" * 100000)
    start = time.monotonic()
    assert f.commit() == ERROR and f.j.exists() and time.monotonic() - start < 4
    release()
    f.wait()
    assert f.kept_saves() == [3], "a backup of a save folder that is half published"
    assert lib.hos_fs_save_commits(slot, 64, folder, 1100) == 3
    assert f.commit() == 0 and f.of(f.c) == 7
    assert lib.hos_fs_save_commits(slot, 64, folder, 1100) == 4, "the slot was written, but no quick save would find it"
    assert f.kept_saves() == [3, 7]
    f.clean()
    # saves one after the other, the copier always in the middle: never a mixed one
    for n in range(8, 40):
        f.save(n)
        time.sleep(0.001 * (n % 7))
    assert f.kept_saves()[-1] == 39 and len(f.names()) <= 3


def case_backup_stopped(lib, root):
    first = not (root / "save").exists()
    f = Backups(lib, root)
    if first:
        f.save(1)
        assert f.kept_saves() == [1]
        (ctypes.c_char * 128).in_dll(lib, "test_room_in").value = b"save-backup"
        f.int("test_end_at").value = 3
        f.save(2)
        time.sleep(20)
    assert len(f.names()) == 2 and f.names()[1] == "copying.tmp", f.names()
    assert f.kept_saves() == [1] and f.of(f.c) == 2, "an unfinished copy has a backup's name, or the save is not whole"
    f.save(3)
    assert f.kept_saves() == [1, 3] and "copying.tmp" not in f.names()


def case_backup_close(lib, root):
    f = Backups(lib, root)
    held, release = hold(f, "\\save\\" + UID + "\\slot_01\\")
    f.save(1)
    held()
    threading.Timer(0.3, release).start()
    lib.hos_fs_hold_saves()
    assert len(f.names()) == 1 and f.of(f.dir / f.names()[0]) == 1, "the close did not wait for the backup"


def case_backup_close_stuck(lib, root):
    f = Backups(lib, root)
    held, release = hold(f, "\\save\\" + UID + "\\slot_01\\")
    f.save(1)
    held()
    start = time.monotonic()
    lib.hos_fs_hold_saves()
    assert time.monotonic() - start < 4 and "not waited for" in f.text()
    release()


def case_backup_then_in_place(lib, root):
    f = Backups(lib, root)
    held, release = hold(f, "\\save\\" + UID + "\\slot_01\\")
    f.save(1)
    held()
    f.unmount()
    (root / "elsewhere").mkdir()
    import _winapi
    _winapi.CreateJunction(str(root / "elsewhere"), str(f.c / "linked"))
    start = time.monotonic()
    f.mount()
    assert time.monotonic() - start < 2 and "using the committed folder" in f.text()
    h = f.open("slot_01/progress.sav")
    failed_save(f, h)
    release()
    f.close(h)
    assert f.of(f.c) == 1 and f.kept() == []
    assert f.commit() == 0
    assert f.kept_saves() == [], "a backup of a save being written in place"
    assert "copying.tmp" not in f.names()


def case_mount_work_held(lib, root):
    f = Backups(lib, root)
    f.save(1)
    f.wait()
    f.unmount()
    release = alone(f.w / "slot_01/progress.sav")
    threading.Timer(0.3, release).start()
    f.mount()
    assert "refusing mount" not in f.text(), "the save was refused for a file held 0.3 s"
    f.save(3)


def case_mount_work_stuck(lib, root):
    first = root / "save-work" / UID
    second = first.with_name(UID + "-2")
    if second.exists():   # (the run after: nothing is held, so the usual folder again, and nothing left beside it)
        f = Backups(lib, root)
        assert first.is_dir() and not second.exists(), "a work copy of the run before was left"
        f.save(6)
        assert f.of(f.c) == 6 and f.of(first) == 6
        return
    f = Backups(lib, root)
    f.save(1)
    f.wait()
    f.unmount()
    alone(first / "slot_01/progress.sav")   # (held to the end of this run, longer than the mount tries)
    f.mount()
    assert "refusing mount" not in f.text() and second.is_dir(), "a held work copy cost the game its save"
    f.w = second
    f.save(3)
    assert f.of(f.c) == 3 and f.of(second) == 3
    f.unmount()
    f.mount()   # (mounted again: in the folder this run has)
    f.save(5)
    assert f.of(f.c) == 5 and f.of(second) == 5 and "refusing mount" not in f.text()
    os._exit(86)


def case_commit_failed_then_through(lib, root):
    f = Backups(lib, root)
    f.save(1)
    assert f.kept_saves() == [1]
    # (another program has a file of the slot and shares nothing of it)
    for name in ("caption.sav", "footprint.sav", "progress.sav"):
        f.replace("slot_01/" + name, b"3" * 100000)
    release = alone(f.c / "slot_01/footprint.sav")
    assert f.commit() == ERROR
    said = [n for n in f.text().splitlines() if "could not be written" in n]
    assert len(said) == 1 and ("error 5;" in said[0] or "error 32;" in said[0]), "a failed save was not said: %s" % said
    release()
    assert f.commit() == 0 and f.of(f.c) == 3
    assert f.kept_saves() == [1, 3] and "went through after 1 failed" in f.text()
    # (a full disk, tried again without end)
    f.replace("slot_01/progress.sav", b"5" * 100000)
    for _ in range(40):
        assert f.full(16, f.commit, "longshot-new") == ERROR
    said = [n for n in f.text().splitlines() if "could not be written" in n]
    assert len(said) == 9 and "error 112;" in said[-1], said


def case_close_between_files(lib, root):
    f = Backups(lib, root)
    f.save(1)
    f.wait()
    names = ("caption.sav", "footprint.sav", "progress.sav")
    f.replace("slot_01/" + names[0], b"3" * 100000)
    closed = threading.Thread(target=lambda: (lib.hos_fs_wait_writes(), lib.hos_fs_hold_saves()))
    closed.start()
    time.sleep(0.1)
    committed = []

    def rest():   # (the game's save thread goes on)
        for name in names[1:]:
            f.replace("slot_01/" + name, b"3" * 100000)
        committed.append(f.commit())
    game = threading.Thread(target=rest, daemon=True)
    game.start()
    game.join(5)
    closed.join(8)
    assert f.of(f.c) == 3, "the save the game was writing was lost at the close"
    assert committed == [0] and not closed.is_alive()


CASES = {n[5:].replace("_", "-"): v for n, v in list(globals().items()) if n.startswith("case_")}
ENDS = {"in-place-stopped", "backup-stopped", "mount-work-stuck"}   # (a case whose first run is ended, exit 86, and whose second looks at what is left)


def build(cc, source, tmp):
    (tmp / "a64.h").write_text(base.A64)
    (tmp / "stubs.c").write_text(base.STUBS)
    (tmp / "hooks.h").write_text(HOOKS)
    (tmp / "hooks.c").write_text(HOOKS_C)
    flags = [cc, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Wno-unused-parameter", "-I", str(tmp), "-I", str(ROOT / "host")]
    # (the copier's end, which the game has no need to ask for)
    (tmp / "nn_fs_test.c").write_text('#include "%s"\nint test_backup_running(void) {\n#ifdef SAVE_BACKUPS\n'
                                      '    return backup_running;\n#else\n    return 0;\n#endif\n}\n' % source.as_posix())
    subprocess.run(flags + ["-include", str(ROOT / "gpu/vk/compat/longshot_env.h"), "-include", str(tmp / "hooks.h"),
                            "-c", str(tmp / "nn_fs_test.c"), "-o", str(tmp / "nn_fs.o")], check=True)
    dll = tmp / "fs.dll"
    subprocess.run(flags + ["-shared", str(tmp / "nn_fs.o"), str(tmp / "stubs.c"), str(tmp / "hooks.c"), *base.ROMFS,
                            "-Wl,--export-all-symbols", "-o", str(dll)], check=True)
    return dll


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="clang")
    p.add_argument("--source", type=Path, default=ROOT / "host" / "nn_fs.c")
    p.add_argument("--case", choices=sorted(CASES))
    p.add_argument("--worker", nargs=3, help=argparse.SUPPRESS)
    a = p.parse_args()
    if a.worker:
        CASES[a.worker[0]](ctypes.CDLL(a.worker[1]), Path(a.worker[2]))
        return
    if sys.platform != "win32":
        print("SKIP: Windows' file sharing")
        return
    failed = 0
    with tempfile.TemporaryDirectory(prefix="save-safety-") as tmp:
        tmp = Path(tmp)
        dll = build(a.cc, a.source.resolve(), tmp)
        for name in [a.case] if a.case else CASES:
            root = tmp / name
            root.mkdir()
            for want in (86, 0) if name in ENDS else (0,):
                got = subprocess.run([sys.executable, "-I", "-B", str(Path(__file__).resolve()), "--worker", name, str(dll),
                                      str(root)], timeout=120,
                                     env={**os.environ, "HOS_SAVE_BACKUPS": "0" if name == "backup-off" else "1"}).returncode
                if got != want:
                    break
            print("%s: %s" % ("PASS" if got == want else "FAIL (exit %d, not %d)" % (got, want), name), flush=True)
            failed += got != want
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
