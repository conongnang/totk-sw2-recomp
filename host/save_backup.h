/* (totk) The last three saves, kept as backups: after a save that wrote a slot (host/nn_fs.c save_publish), the whole save
   folder is copied to <saves>/modstore/save-backup/<YYYYMMDD-HHMMSS>, on a thread of its own, and all but the newest three
   of these folders are deleted. The newest is the save as it is now, the other two the ones before it. HOS_SAVE_BACKUPS=0
   keeps none. Included once, by nn_fs.c, whose file helpers it uses.

   In modstore, beside the quick save: of the saves folder the confined game may write only save, save-work and modstore,
   and the game itself sees none of it. Each backup is a save folder as scripts/totk_saves.py takes one.

   The save comes first:
   - a publish never waits for a copy to finish. It says so (backup_pause), the copier closes its files at the next 64 KB
     and starts again after it; the publish goes on after a quarter second even if the copier never heard. The copier has a
     file of the save open only while it reads it, not while the copy is made or closed (a virus scanner's moment):
     Windows replaces no file that is open, and the Commit would fail and be asked for again;
   - a copy cut by a publish is never kept (backup_turn), so no backup holds files of two saves; nor is one begun after a
     publish that failed half way (backup_half), until the Commit that finishes it, which asks for a backup itself;
   - with little room on the disk none is made: the room is the next save's;
   - a copy that fails is logged and removed, and the older backups stay. An older one goes only once the new one is
     whole, and first under another name, in one step: a folder with a backup's name is a whole backup.

   The names and their order (a player's own folder, or a renamed backup, is neither counted nor deleted; a clock that went
   back; more folders than expected) are after TotK Recomp's runtime/fs_host.c rotate_backup, backup_name, backup_cmp and
   backup_names (github.com/valentderah/totk-pc-recomp at c5b16d34, e95813af and f0de1586; MIT, Copyright (c) 2026
   Valiantsin Dzerakh; LICENSE-MIT). There a Commit moves the save it replaced to the backups; here the save folder stays in place
   and is copied. */
#define SAVE_BACKUPS 3
#define BACKUP_ROOM (256ull << 20)   /* (free space below which none is made; a save is about 20 MB) */
static SRWLOCK backup_io = SRWLOCK_INIT;     /* held by the copier while it has files of the save open */
static volatile LONG backup_pauses;          /* publishes under way */
static volatile LONG backup_turn;            /* counts them */
static volatile LONG backup_half;            /* the last one failed: the save folder may hold files of two saves */
static SRWLOCK backup_lock = SRWLOCK_INIT;   /* the four below */
static char backup_from[HOS_FS_PATH], backup_dir[HOS_FS_PATH];
static int backup_wanted, backup_running, backup_never;

/* Around every change of the committed save: 1 when backup_go_on has the copier's lock to give back */
static int backup_pause(void) {
    InterlockedIncrement(&backup_pauses);
    InterlockedIncrement(&backup_turn);
    const int64_t t0 = hos_now_ns();
    while (!TryAcquireSRWLockExclusive(&backup_io)) {
        if (hos_now_ns() - t0 > 250000000) return 0;
        Sleep(1);
    }
    return 1;
}
static void backup_ask(const char *committed);
static void backup_go_on(int held, int whole, const char *committed) {
    const int was_half = InterlockedExchange(&backup_half, !whole);
    if (held) ReleaseSRWLockExclusive(&backup_io);
    InterlockedDecrement(&backup_pauses);
    if (was_half && whole && committed) backup_ask(committed);
}

/* The names this file gives: YYYYMMDD-HHMMSS, a real time, then -001, -002, ... for more in one second (-1000 after -999) */
#define BACKUP_STAMP 15
typedef char BackupName[40];
static int backup_name(const char *s) {
    static const char digits[] = "0123456789";
    static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (strspn(s, digits) != 8 || s[8] != '-' || strspn(s + 9, digits) != 6) return 0;
    int year, month, day, hour, minute, second;
    if (sscanf(s, "%4d%2d%2d-%2d%2d%2d", &year, &month, &day, &hour, &minute, &second) != 6) return 0;
    const int leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (!year || month < 1 || month > 12 || day < 1 || day > days[month] + (month == 2 && leap) || hour > 23 ||
        minute > 59 || second > 59) return 0;
    if (!s[BACKUP_STAMP]) return 1;
    const char *more = s + BACKUP_STAMP + 1;
    const size_t n = strspn(more, digits);
    /* (18 digits leave room for one more) */
    return s[BACKUP_STAMP] == '-' && !more[n] && n >= 3 && n <= 18 && (n == 3 ? strcmp(more, "000") != 0 : more[0] != '0');
}
static unsigned long long backup_number(const char *name) {
    return name[BACKUP_STAMP] ? strtoull(name + BACKUP_STAMP + 1, NULL, 10) : 0;
}
static int backup_cmp(const void *a, const void *b) {
    const int c = strncmp(a, b, BACKUP_STAMP);
    const unsigned long long x = backup_number(a), y = backup_number(b);
    return c ? c : x < y ? -1 : x > y;
}
typedef struct { BackupName *names; size_t n, cap; } BackupList;
static int backup_list_child(void *arg, const char *name, DWORD at) {
    BackupList *l = arg;
    if (!(at & FILE_ATTRIBUTE_DIRECTORY) || (at & FILE_ATTRIBUTE_REPARSE_POINT) || !backup_name(name)) return 1;
    if (l->n == l->cap) {
        BackupName *more = realloc(l->names, (l->cap + 64) * sizeof *more);
        if (!more) return 0;
        l->names = more, l->cap += 64;
    }
    snprintf(l->names[l->n++], sizeof *l->names, "%s", name);
    return 1;
}
/* Every backup in dir, oldest first */
static int backup_list(const char *dir, BackupList *l) {
    memset(l, 0, sizeof *l);
    if (!save_walk(dir, backup_list_child, l)) { free(l->names); return 0; }
    if (l->n) qsort(l->names, l->n, sizeof *l->names, backup_cmp);
    return 1;
}

static LONG backup_copy_turn;
static int backup_cut(void) { return InterlockedCompareExchange(&backup_turn, 0, 0) != backup_copy_turn; }
static int backup_copy_file(const char *from, const char *to) {
    static char buf[65536];   /* (one copier at a time) */
    HANDLE out = CreateFileA(to, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out == INVALID_HANDLE_VALUE) return 0;
    HANDLE in = backup_cut() ? INVALID_HANDLE_VALUE :
                CreateFileA(from, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, NULL);
    int ok = in != INVALID_HANDLE_VALUE;
    while (ok) {
        DWORD got = 0, put = 0;
        if (backup_cut() || !ReadFile(in, buf, sizeof buf, &got, NULL)) ok = 0;
        else if (!got) break;
        else ok = WriteFile(out, buf, got, &put, NULL) && put == got;
    }
    const DWORD why = GetLastError();
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    const int closed = CloseHandle(out);
    if (!ok) SetLastError(why);
    return ok && closed;
}
static int backup_copy_tree(const char *from, const char *to);
static int backup_copy_child(void *arg, const char *name, DWORD at) {
    const SaveCopy *d = arg;
    char a[HOS_FS_PATH], b[HOS_FS_PATH];
    if (backup_cut() || (at & FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
    if (!save_relative(name)) return 1;   /* (no file of the game's: a commit's staged file) */
    if (!save_join(a, d->from, name) || !save_join(b, d->to, name)) return 0;
    return (at & FILE_ATTRIBUTE_DIRECTORY) ? backup_copy_tree(a, b) : backup_copy_file(a, b);
}
static int backup_copy_tree(const char *from, const char *to) {
    SaveCopy d = {from, to};
    return save_mkdir(to) && save_walk(from, backup_copy_child, &d);
}
/* The copy on the disk itself, before older backups go for it (after the save's files are closed: it takes a while) */
static int backup_flush_child(void *arg, const char *name, DWORD at) {
    char p[HOS_FS_PATH];
    if (!save_join(p, arg, name)) return 0;
    if (at & FILE_ATTRIBUTE_DIRECTORY) return save_walk(p, backup_flush_child, p) && save_sync_directory(p);
    HANDLE h = CreateFileA(p, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    const int ok = FlushFileBuffers(h);
    return CloseHandle(h) && ok;
}
static int backup_move(const char *from, const char *to) {   /* (a virus scanner may have a new file open for a moment) */
    for (int i = 0; i < 20; i++) {
        if (i) Sleep(50);
        if (MoveFileExA(from, to, MOVEFILE_WRITE_THROUGH)) return 1;
    }
    return 0;
}
static int backup_room(const char *dir) {
#ifdef _WIN32
    ULARGE_INTEGER free_now;
    return !GetDiskFreeSpaceExW(FS_W(dir), &free_now, NULL, NULL) || free_now.QuadPart >= BACKUP_ROOM;
#else
    (void)dir;
    return 1;
#endif
}

/* One backup of from in dir: 1 made, 0 failed (said), -1 cut by a publish, to be made again */
static int backup_make(const char *from, const char *dir) {
    const int64_t start = hos_now_ns();
    char tmp[HOS_FS_PATH], gone[HOS_FS_PATH], to[HOS_FS_PATH];
    BackupList l;
    make_dirs(dir);
    /* (names no backup has: what an ended run left of either is removed here) */
    if (!save_mkdir(dir) || !save_join(tmp, dir, "copying.tmp") || !save_join(gone, dir, "removing.tmp") || !save_remove(tmp)) {
        hos_log("fs: save backup: %s cannot be used (error %lu): no backup of this save", dir, GetLastError());
        return 0;
    }
    if (!backup_room(dir)) {
        hos_log("fs: save backup: less than %llu MB free on the disk: no backup of this save", BACKUP_ROOM >> 20);
        return 0;
    }
    while (InterlockedCompareExchange(&backup_pauses, 0, 0)) Sleep(1);
    AcquireSRWLockExclusive(&backup_io);
    backup_copy_turn = InterlockedCompareExchange(&backup_turn, 0, 0);
    const int half = InterlockedCompareExchange(&backup_half, 0, 0);
    int ok = !half && !InterlockedCompareExchange(&backup_pauses, 0, 0) && backup_copy_tree(from, tmp);
    DWORD why = GetLastError();
    const int cut = backup_cut() || InterlockedCompareExchange(&backup_pauses, 0, 0);
    ReleaseSRWLockExclusive(&backup_io);
    if (cut || half) {
        save_remove(tmp);
        return cut ? -1 : 0;
    }
    if (ok && !(ok = save_walk(tmp, backup_flush_child, tmp) && backup_list(dir, &l))) why = GetLastError();
    if (ok) {
        /* (always after the newest: a second backup in one second, or a clock that went back, takes the newest's time
           and the next number; a name before it would be the first to go) */
        BackupName name;
        const time_t t = time(NULL);
        const struct tm *now = localtime(&t);
        if (!now || !strftime(name, sizeof name, "%Y%m%d-%H%M%S", now)) snprintf(name, sizeof name, "20000101-000000");
        if (l.n && strncmp(name, l.names[l.n - 1], BACKUP_STAMP) <= 0)
            snprintf(name, sizeof name, "%.15s-%03llu", l.names[l.n - 1], backup_number(l.names[l.n - 1]) + 1);
        ok = save_join(to, dir, name) && backup_move(tmp, to);
        why = GetLastError();
        for (size_t i = 0; ok && i + SAVE_BACKUPS - 1 < l.n; i++) {
            char old[HOS_FS_PATH];
            if (!save_remove(gone) || !save_join(old, dir, l.names[i]) || !MoveFileExA(old, gone, 0) || !save_remove(gone))
                hos_log("fs: save backup: the old %s could not be removed (error %lu)", l.names[i], GetLastError());
        }
        free(l.names);
    }
    if (ok) hos_log("fs: save backup: %s (%.0f ms)", to, (hos_now_ns() - start) / 1e6);
    else {
        save_remove(tmp);
        hos_log("fs: save backup: the save could not be copied to %s (error %lu): the backups before it stay", dir, why);
    }
    return ok;
}
static DWORD WINAPI backup_main(void *arg) {
    (void)arg;
    for (;;) {
        char from[HOS_FS_PATH], dir[HOS_FS_PATH];
        AcquireSRWLockExclusive(&backup_lock);
        const int go = backup_wanted && !backup_never;
        backup_wanted = 0;
        if (!go) backup_running = 0;
        snprintf(from, sizeof from, "%s", backup_from);
        snprintf(dir, sizeof dir, "%s", backup_dir);
        ReleaseSRWLockExclusive(&backup_lock);
        if (!go) return 0;
        if (backup_make(from, dir) < 0) {
            AcquireSRWLockExclusive(&backup_lock);
            backup_wanted = 1;   /* (of the latest save: a newer one's folder is named by now) */
            ReleaseSRWLockExclusive(&backup_lock);
        }
    }
}
/* A slot was saved in committed: its backup is asked for (save_lock is held: nothing here waits for a disk) */
static void backup_ask(const char *committed) {
    if (!env_on_or("HOS_SAVE_BACKUPS", 1)) return;
    AcquireSRWLockExclusive(&backup_lock);
    snprintf(backup_from, sizeof backup_from, "%s", committed);
    int start = !backup_running && !backup_never &&
                snprintf(backup_dir, sizeof backup_dir, "%s\\modstore\\save-backup", hos_saves_root()) < (int)sizeof backup_dir - 64;
    backup_wanted = backup_running || start;
    if (start) backup_running = 1;
    ReleaseSRWLockExclusive(&backup_lock);
    if (!start) return;
    const HANDLE t = CreateThread(NULL, 0, backup_main, NULL, 0, NULL);
    if (t) { CloseHandle(t); return; }
    AcquireSRWLockExclusive(&backup_lock);
    backup_running = backup_wanted = 0;
    ReleaseSRWLockExclusive(&backup_lock);
    hos_log("fs: save backup: no thread for it: no backup of this save");
}
/* From here on the game writes the save folder itself, with no word when a save is whole: no more backups in this run, and
   none being copied */
static void backup_end(void) {
    AcquireSRWLockExclusive(&backup_lock);
    backup_never = 1;
    ReleaseSRWLockExclusive(&backup_lock);
    backup_go_on(backup_pause(), 1, NULL);
}
/* The game closes: the last save's backup is given two seconds. One cut here is removed at the next backup */
static void backup_wait(void) {
    for (const int64_t t0 = hos_now_ns(); hos_now_ns() - t0 < 2000000000;) {
        AcquireSRWLockShared(&backup_lock);
        const int running = backup_running;
        ReleaseSRWLockShared(&backup_lock);
        if (!running) return;
        Sleep(10);
    }
    hos_log("stop: the save's backup was still being copied after 2 s: not waited for");
}
