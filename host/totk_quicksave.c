/* (totk, fix/quicksave) Quick save and quick load: one key saves the game at once, another loads that save. F6 and F7
   by default (the Controls tab's Quick save key and Quick load key, settings quicksave_key and quickload_key; a key
   cleared: that one is off). Keyboard and mouse keys alone: a controller has no button to spare.

   Quick save asks the game for one of its own autosaves, as the sequence node OneShotAutoSaveMgrRequestAutoSave does
   (its execute: Switch 2 main 0x825d8740; Switch 1 1.4.3 main+0x24fed3c): the game's root (the pointer the GOT entry
   0x83ac2e28 holds) has the AutoSaveMgr as its component 10 (component getter 0x803d815c, cast through the component's
   vtable's first method with AutoSaveMgr's type 0x80c6282c), "would it autosave now" is 0x80275e84 (mgr, kind, 0) and
   the request 0x820401a4 (mgr, kind), kind 4 as the node asks. So the save is the game's own, written by the game
   (its autosave icon shows), into one of its autosave slots (the oldest autosave is replaced, as by any autosave).
   The check holds autosaves back for some ten minutes after the last one (the manager's timer, mgr+0x150, seconds); a
   quick save is the player's own and skips that wait, as Save in the System tab does, and puts the timer back when the
   game says no for another reason (a cutscene, an event, a fight). The request sets bit 0 of the byte at
   [mgr+0x128]+5, unless the manager's state says no (+0x1a0 set and +0x1a4 3). host/nn_fs.c says which slot folder the
   next commit wrote (hos_fs_save_commits); that folder is copied, on a thread of its own, to
   <saves>/modstore/quicksave/slot (written beside it, then moved into place), its name in slot.txt. When no commit
   comes within 5 s the game held the save back: the request is withdrawn, so the game does not save later on its own.

   Quick load: nothing in play asks the game for a load; it starts one only from the load list of its pause menu (or
   Game Over), and loads the slot that list names. So quick load presses through that menu as a player would: Plus,
   R to the System tab (R stops at the last tab), Load, A on the list's first save, Up and A on the confirmation (it opens on Cancel); from just
   before that last A on, the game's reads of a slot's files open the quick save's (host/nn_fs.c
   hos_fs_save_read_from), so it loads the quick save whichever slot the list offered, and no slot is written for it.
   The presses go by the game's presents, not by what is on the screen (the Switch 1 port looks at the game's UI; this
   port has no such reads yet): the menus take the frames below in the runs that made them. While quick load presses, the game gets
   its presses alone, not the player's. The redirect ends once the quick save's files were read and no read came for
   READ_QUIET_MS, or READ_MAX_MS after the confirmation.

   The game's functions are called from a guest thread, inside its pad read (host/nn_hid.c npad_states, with that
   thread's context), as the game's own events call them from its job threads. Several threads read the pad: one at a
   time steps quick save and quick load (qs_lock); the others get the same presses.

   After TotK Recomp's runtime/quicksave.c (valentderah/totk-pc-recomp, MIT, Copyright (c) 2026 Valiantsin Dzerakh;
   docs/totk/branch-quicksave.md has how its Switch 1 addresses were found again in the Switch 2 main, by the code's
   shape). TotK's build only (hos_game_is_totk), and only when the code's words are the ones this was written for.
   TotK Recomp's permission notice:

     Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
     documentation files (the "Software"), to deal in the Software without restriction, including without limitation
     the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
     permit persons to whom the Software is furnished to do so, subject to the following conditions:

     The above copyright notice and this permission notice shall be included in all copies or substantial portions of
     the Software.

     THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
     THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
     AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
     TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
     SOFTWARE. */
#include "hos.h"
#include "game_call.h"
#include "game_settings.h"
#include "save_dir.h"   /* (hos_saves_root: the profile's saves/) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

uint32_t hos_fs_save_commits(char *slot, size_t cap, char *dir, size_t dir_cap);   /* (nn_fs.c) */
uint32_t hos_fs_save_commits_now(void);                                            /* (nn_fs.c) */
void hos_fs_save_read_from(const char *dir);                                       /* (nn_fs.c) */
int hos_fs_save_read_from_hits(void);                                              /* (nn_fs.c) */
int hos_hid_key_down(int vk);                                                      /* (nn_hid.c) */

/* Switch 2 main (build 6fc84352), guest addresses */
#define ROOT_GOT 0x83ac2e28ull    /* the GOT entry of the game's root pointer: root = [[ROOT_GOT]] */
#define COMPONENT 0x803d815cull   /* (root, index): the root's component of that index, 0 when none */
#define AUTOSAVE_INDEX 10         /* the AutoSaveMgr's component index */
#define AUTOSAVE_TYPE 0x80c6282cull   /* (): AutoSaveMgr's type, for the component's cast (its vtable's first method) */
#define AUTOSAVE_CAN 0x80275e84ull    /* (mgr, kind, 0): bit 0 when the game would autosave now */
#define AUTOSAVE_REQ 0x820401a4ull    /* (mgr, kind): queue an autosave */
#define AUTOSAVE_KIND 4               /* the kind OneShotAutoSaveMgrRequestAutoSave asks for */
#define MGR_TIMER 0x150               /* mgr+0x150: seconds left of the wait after the last autosave (float) */
#define MGR_REQ_FLAGS 0x128           /* [mgr+0x128]+5: the request byte; AUTOSAVE_REQ sets its bit 0 */
#define MGR_SIZE 0x1a8
#define SAVE_MS 5000                  /* the most from the request to the commit (0.5 s seen on Switch 1) */

/* Words of the code this was written for, as this build has them: anything else (another build, a patch) leaves quick
   save off. The node's execute calls the component getter with 10 and the request with 4 (the bl words name the two
   functions); the request's state test and its flag; the check's timer against FLT_EPSILON. */
#define NODE_EXECUTE 0x825d8740ull
static const struct { uint64_t at; uint32_t w[4]; } expect[] = {
    {NODE_EXECUTE + 0x1c, {0x52800141, 0xf9400100, 0x9777fe7e, 0xb4000160}},   /* mov w1,#10; ldr x0,[x8]; bl COMPONENT */
    {NODE_EXECUTE + 0x4c, {0x52800081, 0x97e99e85, 0xb9401a68, 0x52b00009}},   /* mov w1,#4; bl AUTOSAVE_REQ */
    {AUTOSAVE_REQ + 0x34, {0x39468268, 0x340000c8, 0xb941a668, 0x71000d1f}},   /* ldrb w8,[x19,#0x1a0]; ...; ldr w8,[x19,#0x1a4] */
    {AUTOSAVE_REQ + 0x50, {0xf9409668, 0x39401509, 0x32000129, 0x39001509}},   /* ldr x8,[x19,#0x128]; ldrb w9,[x8,#5]; orr; strb */
    {AUTOSAVE_CAN, {0xb9414c08, 0x371004c8, 0xd503237f, 0xa9bd7bfd}},          /* ldr w8,[x0,#0x14c]; tbnz w8,#2 */
    {AUTOSAVE_CAN + 0x78, {0xbd415260, 0x0f016681, 0x1e212000, 0x54000349}},   /* ldr s0,[x19,#0x150]; movi; fcmp; b.ls */
};

enum { REQ_NONE, REQ_SAVE, REQ_LOAD };
static volatile LONG request;   /* REQ_*: set by the keys, taken by the thread that steps */
static SRWLOCK qs_lock = SRWLOCK_INIT;

static int mapped(uint64_t a, uint64_t n) { return a >= 0x10000 && hos_mem_region(a, n); }

/* 1 when this is TotK's build and the functions are the ones written for (said once) */
static int usable(void) {
    static int ok = -1;
    if (ok >= 0) return ok;
    ok = hos_game_is_totk();
    for (size_t i = 0; ok && i < sizeof expect / sizeof *expect; i++) {
        if (!mapped(expect[i].at, 16)) ok = 0;
        else
            for (int k = 0; k < 4; k++)
                if (G32(expect[i].at + 4 * (uint64_t)k) != expect[i].w[k]) ok = 0;
    }
    ok = ok && game_has(NODE_EXECUTE) && game_has(COMPONENT) && game_has(AUTOSAVE_TYPE) && game_has(AUTOSAVE_CAN) &&
         game_has(AUTOSAVE_REQ);
    if (hos_game_is_totk())
        hos_log("quicksave: %s", ok ? "quick save and quick load are ready (the Controls tab's keys, F6 and F7 by default)"
                                    : "the game's AutoSaveMgr functions are not the ones expected: quick save and load stay off");
    return ok;
}

static void path_of(char *out, size_t cap, const char *leaf) {
    snprintf(out, cap, "%s\\modstore\\quicksave%s%s", hos_saves_root(), leaf ? "\\" : "", leaf ? leaf : "");
}

/* ---- quick save ---- */
static int saving;              /* 1 waiting for the commit, 2 copying (atomic) */
static uint32_t commits_before;
static int64_t save_started;
static uint64_t req_byte;       /* the request byte AUTOSAVE_REQ set; 0 when the game's own request was pending */
static float wait_left;         /* the game's autosave wait that the request skipped, in seconds */

static int call(Ctx *c, uint64_t fn, int n, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t *ret) {
    const uint64_t args[3] = {a0, a1, a2};
    *ret = 0;
    return game_call(c, fn, 0, n, args, ret);
}

/* The AutoSaveMgr, found and cast as the node's execute does; 0 when the game has none (no save loaded) */
static uint64_t autosave_mgr(Ctx *c) {
    if (!mapped(ROOT_GOT, 8)) return 0;
    const uint64_t holder = G64(ROOT_GOT);
    if (!mapped(holder, 8)) return 0;
    const uint64_t root = G64(holder);
    uint64_t mgr, type, cast;
    if (!mapped(root, 8) || !call(c, COMPONENT, 2, root, AUTOSAVE_INDEX, 0, &mgr) || !mapped(mgr, MGR_SIZE)) return 0;
    const uint64_t vt = G64(mgr);
    if (!mapped(vt, 8) || !game_has(G64(vt)) || !call(c, AUTOSAVE_TYPE, 0, 0, 0, 0, &type)) return 0;
    return call(c, G64(vt), 2, mgr, type, 0, &cast) && cast ? mgr : 0;
}

static void save_start(Ctx *c) {
    const uint64_t mgr = autosave_mgr(c);
    if (!mgr) { hos_log("quicksave: not now: no save is loaded (the game has no AutoSaveMgr)"); return; }
    /* (the wait after the game's last autosave is skipped; the game's other reasons stay) */
    float timer;
    memcpy(&timer, GP(mgr + MGR_TIMER), 4);
    const float zero = 0;
    hos_guest_copy(mgr + MGR_TIMER, &zero, 4);
    uint64_t can = 0;
    call(c, AUTOSAVE_CAN, 3, mgr, AUTOSAVE_KIND, 0, &can);
    can &= 1;
    if (can && *(uint8_t *)GP(mgr + 0x1a0) && G32(mgr + 0x1a4) == 3) can = 0;
    if (!can) {
        hos_guest_copy(mgr + MGR_TIMER, &timer, 4);   /* (the game's own wait goes on as it was) */
        hos_log("quicksave: not now: the game would not autosave here (a cutscene, an event, a fight, or no control of Link)");
        return;
    }
    if (timer > 0) hos_log("quicksave: the game's autosave wait (%.0f s left) skipped", timer);
    const uint64_t flags = G64(mgr + MGR_REQ_FLAGS) + 5;
    if (!mapped(flags, 1)) {
        hos_guest_copy(mgr + MGR_TIMER, &timer, 4);
        hos_log("quicksave: the AutoSaveMgr has no request flags: not saved");
        return;
    }
    const int pending = *(volatile uint8_t *)GP(flags) & 1;
    commits_before = hos_fs_save_commits(NULL, 0, NULL, 0);
    uint64_t unused;
    call(c, AUTOSAVE_REQ, 2, mgr, AUTOSAVE_KIND, 0, &unused);
    if (!(*(volatile uint8_t *)GP(flags) & 1)) {
        hos_guest_copy(mgr + MGR_TIMER, &timer, 4);
        hos_log("quicksave: not now: the game dropped the request");
        return;
    }
    req_byte = pending ? 0 : flags;
    wait_left = timer;
    save_started = hos_now_ns();
    __atomic_store_n(&saving, 1, __ATOMIC_RELEASE);
    hos_log("quicksave: autosave requested");
}

/* One file's bytes copied, read and written by hand: CopyFile also copies the file's security and streams, which the
   confined game may not set (run qs-1: refused) */
static int copy_file(const char *from, const char *to) {
    FILE *in = fopen(from, "rb");
    if (!in) return 0;
    FILE *out = fopen(to, "wb");
    int ok = out != NULL;
    char buf[65536];
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, n, out) == n;
    if (ok && ferror(in)) ok = 0;
    fclose(in);
    if (out) ok = !fclose(out) && ok;
    return ok;
}

/* A folder copied file by file (the slot's files; a slot has no folders); the first file that fails is logged */
static int copy_dir(const char *from, const char *to) {
    char pattern[1200], a[1200], b[1200];
    snprintf(pattern, sizeof pattern, "%s\\*", from);
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA(pattern, &fd);
    if (f == INVALID_HANDLE_VALUE) return 0;
    int ok = 1, files = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        snprintf(a, sizeof a, "%s\\%s", from, fd.cFileName);
        snprintf(b, sizeof b, "%s\\%s", to, fd.cFileName);
        if (ok && !copy_file(a, b)) ok = 0, hos_log("quicksave: %s could not be copied (error %lu)", a, GetLastError());
        files++;
    } while (FindNextFileA(f, &fd));
    FindClose(f);
    return ok && files;
}
static void remove_dir(const char *dir) {
    char pattern[1200], a[1200];
    snprintf(pattern, sizeof pattern, "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA(pattern, &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            snprintf(a, sizeof a, "%s\\%s", dir, fd.cFileName);
            DeleteFileA(a);
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    RemoveDirectoryA(dir);
}

/* A folder renamed; tried for a second, as a virus scanner may have one of its new files open for a moment */
static int move_dir(const char *from, const char *to) {
    for (int tries = 0; tries <= 20; tries++) {
        if (tries) Sleep(50);
        if (MoveFileExA(from, to, 0)) return 1;
    }
    return 0;
}

/* The slot the autosave wrote, copied to <saves>/modstore/quicksave/slot: into slot.new, then the old slot moved to
   slot.old and slot.new to slot, so a cut copy never leaves a half quick save in place */
static char copy_slot[64], copy_from[1100];
static DWORD WINAPI copy_main(void *arg) {
    (void)arg;
    char dir[1100], slot[1200], fresh[1200], old[1200], note[1200], tmp[1200];
    path_of(dir, sizeof dir, NULL), path_of(slot, sizeof slot, "slot"), path_of(fresh, sizeof fresh, "slot.new");
    path_of(old, sizeof old, "slot.old"), path_of(note, sizeof note, "slot.txt"), path_of(tmp, sizeof tmp, "slot.txt.tmp");
    char modstore[1100];
    snprintf(modstore, sizeof modstore, "%s\\modstore", hos_saves_root());
    CreateDirectoryA(modstore, NULL);
    CreateDirectoryA(dir, NULL);
    remove_dir(fresh);
    /* (a game ended between the two moves below: slot.old is the only quick save there is, kept until the new one is whole) */
    if (GetFileAttributesA(slot) == INVALID_FILE_ATTRIBUTES) MoveFileExA(old, slot, 0);
    remove_dir(old);
    int ok = CreateDirectoryA(fresh, NULL) && copy_dir(copy_from, fresh);
    if (ok && GetFileAttributesA(slot) != INVALID_FILE_ATTRIBUTES) ok = move_dir(slot, old);
    if (ok) ok = move_dir(fresh, slot);
    if (ok) {
        remove_dir(old);
        FILE *f = fopen(tmp, "wb");
        int w = f && fputs(copy_slot, f) >= 0;
        if (f) w = !fclose(f) && w;
        if (w) MoveFileExA(tmp, note, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        hos_log("quicksave: saved: the game's autosave in %s (%.1f s after the key), kept in %s", copy_slot,
                (hos_now_ns() - save_started) / 1e9, slot);
    } else {
        hos_log("quicksave: the autosave in %s could not be copied to %s (error %lu): the quick save is the one before",
                copy_from, slot, GetLastError());
        if (GetFileAttributesA(slot) == INVALID_FILE_ATTRIBUTES) move_dir(old, slot);
    }
    __atomic_store_n(&saving, 0, __ATOMIC_RELEASE);
    return 0;
}

/* After the request: the first commit that wrote a slot folder is the autosave */
static void save_wait(Ctx *c) {
    if (__atomic_load_n(&saving, __ATOMIC_ACQUIRE) != 1) return;   /* (2: the copy runs) */
    char slot[64] = "", dir[1100] = "";
    /* (the pad is read on the game's main and job threads: the count is looked at without a lock, as a Commit holds the
       save's for 10 to 55 ms, and up to a second a file while another program has one open) */
    if (hos_fs_save_commits_now() != commits_before) hos_fs_save_commits(slot, sizeof slot, dir, sizeof dir);
    if (!slot[0] || !dir[0]) {
        if (hos_now_ns() - save_started > (int64_t)SAVE_MS * 1000000) {
            /* (the game took the request and held the save back: the request is taken back, so it does not save some
               time later on its own; atomic, as the game's job threads change other bits of the byte) */
            /* (only of the AutoSaveMgr that took it: a load or the title screen since then ended that one, and its memory
               may hold anything. The wait goes back with the request, or the game would autosave as soon as it could) */
            const uint64_t mgr = req_byte ? autosave_mgr(c) : 0;
            const int ours = mgr && G64(mgr + MGR_REQ_FLAGS) + 5 == req_byte && mapped(req_byte, 1);
            if (ours) {
                __atomic_fetch_and((uint8_t *)GP(req_byte), (uint8_t)~1u, __ATOMIC_SEQ_CST);
                HOS_WRITTEN(GP(req_byte), 1);
                float timer;
                memcpy(&timer, GP(mgr + MGR_TIMER), 4);
                if (timer <= 0 && wait_left > 0) hos_guest_copy(mgr + MGR_TIMER, &wait_left, 4);
            }
            __atomic_store_n(&saving, 0, __ATOMIC_RELEASE);
            hos_log("quicksave: not now: the game held the autosave back%s", ours ? "; the request is withdrawn" : "");
        }
        return;
    }
    __atomic_store_n(&saving, 2, __ATOMIC_RELEASE);
    snprintf(copy_slot, sizeof copy_slot, "%s", slot);
    snprintf(copy_from, sizeof copy_from, "%s", dir);
    const HANDLE t = CreateThread(NULL, 0, copy_main, NULL, 0, NULL);   /* (no file copy on the game's thread) */
    if (t) CloseHandle(t);
    else copy_main(NULL);
}

/* (host/hos_close.c hos_close_finish) The game closes or restarts: a quick save being made is waited for, at most 3 s. Its copy
   is a thread of its own, which the process's end would stop; the quick save before it is safe either way (copy_main). One
   whose autosave is asked for and not written yet waits for the game's Commit for a second from the key at most (0.5 s seen on
   Switch 1): it never comes when the game holds the save back or has stopped. Its copy begins with the next read of the pad,
   or here, when the game reads the pad no more. The wait is TotK Recomp's (f5170edd, for its menu's restart) */
void hos_totk_quicksave_finish(void) {
    const int64_t t0 = hos_now_ns();
    int state, waited = 0;
    while ((state = __atomic_load_n(&saving, __ATOMIC_ACQUIRE)) != 0) {
        const int64_t now = hos_now_ns();
        if (now - t0 >= 3000000000LL) {
            hos_log("stop: a quick save was still being copied after 3 s: not waited for, the quick save is the one before");
            return;
        }
        if (state == 1) {
            if (now - save_started >= 1000000000LL) return;   /* (not a quick save yet: save_wait withdraws it after 5 s) */
            if (hos_fs_save_commits_now() != commits_before && TryAcquireSRWLockExclusive(&qs_lock)) {
                save_wait(NULL);   /* (no guest call: that is only for a request 5 s old) */
                ReleaseSRWLockExclusive(&qs_lock);
            }
        }
        waited = 1;
        hos_sleep_ns(10000000);
    }
    if (waited) hos_log("stop: a quick save was being made: waited %.0f ms for it", (double)(hos_now_ns() - t0) / 1e6);
}

/* ---- quick load: the pause menu's Load, pressed by the game's frames ---- */
/* Each step: the button pressed (a HidNpadButton bit; -1 none), how many of the game's presents it is held, and how
   many it waits after its release. Counted in presents, not in wall time: the menus open and slide at the game's own
   pace, and a game running slower (a window in the background, a busy scene) took the presses of a wall clock before
   its menus were up (runs qs-2 to qs-4: the System tab still sliding in when Down came) */
enum { B_A = 0, B_B = 1, B_R = 7, B_PLUS = 10, B_UP = 13, B_DOWN = 15 };
typedef struct { int bit, hold, after; const char *what; } Step;
extern volatile LONG64 hos_present_count;   /* (display.c: the game's presents) */
static const Step steps[] = {
    {B_PLUS, 8, 100, "Plus: the pause menu"},
#define R_STEP {B_R, 6, 18, "R"}   /* (twelve: R stops at the last tab, System) */
    R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP, R_STEP,
#undef R_STEP
    {-1, 0, 150, "the System tab slides in"},
    {B_DOWN, 6, 50, "Down: Load"},
    {B_A, 6, 180, "A: the list of saves"},
    {B_A, 6, 120, "A: the first save"},
    {B_UP, 6, 40, "Up: Load (the question opens on Cancel: run qs-5)"},
    {-2, 0, 0, "the quick save's files"},   /* (the redirect starts: the next A loads) */
    {B_A, 6, 0, "A: Load"},
};
#define NSTEPS ((int)(sizeof steps / sizeof *steps))
#define READ_QUIET_MS 10000   /* the redirect ends this long after the quick save's last read, or after the confirmation when
                                 no file was read: a load the player starts later from the game's own list is of the save he
                                 chose, not of the quick save */
#define READ_MAX_MS 120000    /* and this long after the confirmation, whatever happened */

static struct {
    int step;              /* the step running, -1 none */
    int64_t step_at;       /* the present it began at */
    int64_t reading;       /* when the redirect began, 0 none */
    int hits;              /* the redirected reads seen at the last look */
    int64_t last_hit;      /* when they last grew */
} m = {-1, 0, 0, 0, 0};

static void reads_end(const char *why) {
    hos_fs_save_read_from(NULL);
    hos_log("quickload: slot reads go to the save again (%s, %d files read from the quick save)", why, m.hits);
    m.reading = 0;
}

static void reads_watch(int64_t now) {
    const int hits = hos_fs_save_read_from_hits();
    if (hits != m.hits) m.hits = hits, m.last_hit = now;
    if (now - m.reading > (int64_t)READ_MAX_MS * 1000000) reads_end("the load did not end in time");
    else if (now - m.last_hit > (int64_t)READ_QUIET_MS * 1000000)   /* (last_hit is the redirect's start until a file is read) */
        reads_end(m.hits ? "the load is over" : "the presses did not reach the load");
}

/* Whether the game may still read the quick save's files, so neither key may begin: a quick save would move the folder away
   under the reads, a second quick load would end the redirect between two files of one load. With no file read in the time
   the load's reads take to begin, the presses did not reach the load, and both keys work again */
static int reads_busy(int64_t now) {
    return m.reading && (m.hits || now - m.reading <= (int64_t)READ_QUIET_MS * 1000000);
}

/* Quick load's presses for this read: 1 while it runs (*buttons its press or none) */
static int load_step(uint64_t *buttons, int64_t now) {
    if (m.step < 0) {
        char slot[1200];
        path_of(slot, sizeof slot, "slot");
        if (GetFileAttributesA(slot) == INVALID_FILE_ATTRIBUTES) {   /* (a game ended between copy_main's two moves: the one before) */
            char old[1200];
            path_of(old, sizeof old, "slot.old");
            if (MoveFileExA(old, slot, 0)) hos_log("quickload: the last quick save was cut short: the one before it");
        }
        if (GetFileAttributesA(slot) == INVALID_FILE_ATTRIBUTES) {
            hos_log("quickload: there is no quick save yet (%s)", slot);
            return 0;
        }
        if (m.reading) reads_end("a new quick load");
        hos_log("quickload: through the game's pause menu (Plus, R to System, Load, the first save, Up, Load)");
        m.step = 0, m.step_at = hos_present_count;
    }
    const int64_t presents = hos_present_count;
    for (;;) {
        const Step *s = &steps[m.step];
        const int64_t in = presents - m.step_at;
        if (s->bit == -2) {
            char slot[1200];
            path_of(slot, sizeof slot, "slot");
            hos_fs_save_read_from(slot);
            m.reading = now, m.hits = 0, m.last_hit = now;
        } else if (in < s->hold + s->after) {
            *buttons = s->bit >= 0 && in < s->hold ? 1ull << s->bit : 0;
            return 1;
        }
        if (++m.step == NSTEPS) {
            hos_log("quickload: the presses are done; the game loads the quick save");
            m.step = -1;
            *buttons = 0;
            return 1;
        }
        m.step_at = presents;
    }
}

/* The keys, edge-triggered: a press asks once */
static void keys_read(void) {
    static int held_s, held_l;
    const int ks = HOS_SETTING(quicksave_key, VK_F6), kl = HOS_SETTING(quickload_key, VK_F7);
    const int s = ks > 0 && hos_hid_key_down(ks), l = kl > 0 && kl != ks && hos_hid_key_down(kl);
    if (s && !held_s) InterlockedCompareExchange(&request, REQ_SAVE, REQ_NONE);
    if (l && !held_l) InterlockedCompareExchange(&request, REQ_LOAD, REQ_NONE);
    held_s = s, held_l = l;
}

/* (host/nn_hid.c npad_states, each read of the first pad, with the reading guest thread's context) The game's buttons
   for this read: the player's, or quick load's presses while it runs; quick save runs here between two of the game's
   own calls */
static volatile LONG loading;
/* (host/totk_menu.c: the mouse moves no focus while quick load presses through the menus) */
int hos_totk_quickload_running(void) {
    return __atomic_load_n(&loading, __ATOMIC_ACQUIRE) || InterlockedCompareExchange(&request, REQ_NONE, REQ_NONE) == REQ_LOAD;
}
uint64_t hos_totk_quicksave_input(Ctx *c, uint64_t buttons, int32_t stick[4]) {
    if (!hos_game_is_totk()) return buttons;
    static int64_t press_until;   /* (the press other readers give while the stepping thread holds the lock) */
    static uint64_t press_bits;
    if (!TryAcquireSRWLockExclusive(&qs_lock)) {
        if (!__atomic_load_n(&loading, __ATOMIC_ACQUIRE)) return buttons;
        memset(stick, 0, 4 * sizeof *stick);
        return hos_now_ns() < __atomic_load_n(&press_until, __ATOMIC_RELAXED) ? __atomic_load_n(&press_bits, __ATOMIC_RELAXED) : 0;
    }
    const int64_t now = hos_now_ns();
    keys_read();
    if (m.reading) reads_watch(now);
    const LONG want = InterlockedCompareExchange(&request, REQ_NONE, REQ_NONE);
    if (want != REQ_NONE || __atomic_load_n(&saving, __ATOMIC_ACQUIRE) || m.step >= 0) {
        if (!usable()) InterlockedExchange(&request, REQ_NONE);
        else if (__atomic_load_n(&saving, __ATOMIC_ACQUIRE)) {
            save_wait(c);
            if (want == REQ_SAVE) InterlockedExchange(&request, REQ_NONE);   /* (a key pressed while it saves is dropped) */
        } else if (m.step < 0 && reads_busy(now)) {   /* (TotK Recomp a5dacb9f: dropped, not queued) */
            InterlockedExchange(&request, REQ_NONE);
            hos_log("%s: not now: the game is still reading the quick save", want == REQ_SAVE ? "quicksave" : "quickload");
        } else if (m.step >= 0 || want == REQ_LOAD) {
            if (want != REQ_NONE) InterlockedExchange(&request, REQ_NONE);   /* (and one pressed while it loads) */
            uint64_t b = 0;
            if (load_step(&b, now)) {
                __atomic_store_n(&press_bits, b, __ATOMIC_RELAXED);
                __atomic_store_n(&press_until, now + 40000000, __ATOMIC_RELAXED);
                __atomic_store_n(&loading, m.step >= 0, __ATOMIC_RELEASE);
                memset(stick, 0, 4 * sizeof *stick);
                buttons = b;
            } else {
                __atomic_store_n(&loading, 0, __ATOMIC_RELEASE);
            }
        } else if (want == REQ_SAVE) {
            InterlockedExchange(&request, REQ_NONE);
            if (m.reading) reads_end("a new quick save");   /* (nothing was read: no load may begin on the folder now) */
            save_start(c);
        }
    }
    ReleaseSRWLockExclusive(&qs_lock);
    return buttons;
}
