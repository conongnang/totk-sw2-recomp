/* (longshot) Play time: how long the player has played in this profile, across runs. Neither the game nor Longshot keeps
 * one a player can see (TotK shows none, and the console's play log is not there), so the host counts it.
 *
 * One host thread wakes every second and adds the time since its last wake when the game presented a frame meanwhile
 * (hos_present_count) and its window is the one in front (the foreground window is this process's). So the shader
 * preparation before the first frame, a window left in the background and a hung game do not count; loading screens
 * and the game's own menus do, as they present frames. One wake adds at most TICK_CAP_MS, so a PC that slept with the
 * game open adds two seconds, not the night.
 *
 * The total is kept in the profile, in <profile>/saves/modstore/playtime.txt (of the profile, the confined game writes
 * only the saves folder's save/, save-work/ and modstore/: docs/dev/reference/sandbox.md; it goes with the saves when a
 * profile is copied), plain text "total_seconds <n>". It is written whole to
 * a temporary file that then replaces the old one (MoveFileEx), every SAVE_EVERY_MS while it grows, so a crash loses at
 * most that and a cut write never leaves half a file. A file that does not read as that is kept as playtime.txt.bad and
 * the count starts again from zero; if even that fails, counting stays off for the run so the unread total is never
 * written over. Without a profile (LONGSHOT_PROFILE) nothing is counted. The log says the total at the start and every
 * LOG_EVERY_MS.
 *
 * From valentderah/totk-pc-recomp runtime/playtime.c (MIT), Copyright (c) 2026 Valiantsin Dzerakh. Its permission
 * notice:
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
 *   documentation files (the "Software"), to deal in the Software without restriction, including without limitation
 *   the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 *   permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in all copies or substantial portions of
 *   the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
 *   THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 *   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *   SOFTWARE. */
#include "playtime.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TICK_MS 1000
#define TICK_CAP_MS 2000
#define SAVE_EVERY_MS 30000
#define LOG_EVERY_MS (10 * 60 * 1000)
#define TOTAL_CAP_S (100ull * 365 * 24 * 3600) /* a hundred years: anything larger is a damaged file */

int hos_playtime_parse(const char *b, size_t n, uint64_t *seconds) {
    if (n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3)) b += 3, n -= 3;   /* (a byte order mark an editor may add) */
    static const char head[] = "total_seconds ";
    const size_t h = sizeof head - 1;
    if (n <= h || memcmp(b, head, h)) return 0;
    uint64_t v = 0;
    size_t i = h;
    for (; i < n && b[i] >= '0' && b[i] <= '9'; i++) {
        v = v * 10 + (uint64_t)(b[i] - '0');
        if (v > TOTAL_CAP_S) return 0;
    }
    if (i == h) return 0;
    while (i < n && (b[i] == '\r' || b[i] == '\n')) i++;
    if (i != n) return 0;
    *seconds = v;
    return 1;
}

int hos_playtime_format(uint64_t seconds, char *out, size_t cap) {
    return snprintf(out, cap, "total_seconds %" PRIu64 "\n", seconds);
}

#ifdef _WIN32
#include <windows.h>

#include "hos.h"
#ifndef LONGSHOT_ENV_H   /* (env_on: the switches' one rule) */
#include "../gpu/vk/compat/longshot_env.h"
#endif
#include "longshot_profile.h"

extern volatile LONG64 hos_present_count;   /* (display.c: the game's presents) */

static SRWLOCK lock = SRWLOCK_INIT;
static uint64_t total_ms, saved_ms;
static int counting;   /* 1 once the total is read (or found missing) */
static char path[1100], tmp[1110], bad[1110];

uint64_t hos_playtime_seconds(void) {
    AcquireSRWLockShared(&lock);
    const uint64_t s = counting ? total_ms / 1000 : 0;
    ReleaseSRWLockShared(&lock);
    return s;
}

/* The file read: 1 counting from its total (or from 0 when there is none), 0 when counting must stay off */
static int load(void) {
    FILE *f = fopen(path, "rb");
    if (!f) return GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES;   /* (none yet: from 0) */
    char b[128];
    const size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    uint64_t s;
    if (n < sizeof b && hos_playtime_parse(b, n, &s)) {
        total_ms = saved_ms = s * 1000;
        return 1;
    }
    if (!MoveFileExA(path, bad, MOVEFILE_REPLACE_EXISTING)) {
        hos_log("playtime: %s does not read as a play time and cannot be put aside: not counted this run", path);
        return 0;
    }
    hos_log("playtime: %s did not read as a play time: kept as playtime.txt.bad, counted from 0", path);
    return 1;
}

/* The total written whole to the temporary file, then over the old one */
static void save(uint64_t ms) {
    char text[64];
    const int n = hos_playtime_format(ms / 1000, text, sizeof text);
    FILE *f = fopen(tmp, "wb");
    int ok = f && fwrite(text, 1, (size_t)n, f) == (size_t)n;
    if (f) ok = !fclose(f) && ok;
    if (ok) ok = MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) {
        static int told;
        if (!told++) hos_log("playtime: %s could not be written", path);
        DeleteFileA(tmp);
        return;
    }
    saved_ms = ms;
}

static int game_in_front(void) {
    static int background = -1;   /* (HOS_PLAYTIME_BACKGROUND=1, a test's: a window in the background counts too) */
    if (background < 0) background = env_on("HOS_PLAYTIME_BACKGROUND");
    if (background) return 1;
    DWORD pid = 0;
    const HWND w = GetForegroundWindow();
    return w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId() && !IsIconic(w);
}

static void say(uint64_t ms) {
    const uint64_t m = ms / 60000;
    hos_log("playtime: %" PRIu64 " h %02" PRIu64 " min played in this profile", m / 60, m % 60);
}

static DWORD WINAPI run(LPVOID unused) {
    (void)unused;
    uint64_t last = GetTickCount64(), last_save = last, last_log = last;
    LONG64 presents = hos_present_count;
    for (;;) {
        Sleep(TICK_MS);
        const uint64_t now = GetTickCount64();
        uint64_t step = now - last;
        last = now;
        const LONG64 p = hos_present_count;
        const int played = p != presents && game_in_front();
        presents = p;
        if (step > TICK_CAP_MS) step = TICK_CAP_MS;
        AcquireSRWLockExclusive(&lock);
        if (played) total_ms += step;
        const uint64_t total = total_ms;
        ReleaseSRWLockExclusive(&lock);
        if (total != saved_ms && now - last_save >= SAVE_EVERY_MS) save(total), last_save = now;
        if (now - last_log >= LOG_EVERY_MS) say(total), last_log = now;
    }
    return 0;
}

void hos_playtime_start(void) {
    char saves[1000];
    if (!longshot_profile_saves(getenv(LONGSHOT_PROFILE), '\\', saves, sizeof saves)) {
        hos_log("playtime: no profile (LONGSHOT_PROFILE): play time is not counted");
        return;
    }
    /* (the saves folder's modstore/: of the profile's saves/, the confined game writes save/, save-work/ and modstore/
       alone, and modstore/ is Longshot's own data beside the saves rather than the game's) */
    char dir[1020];
    snprintf(dir, sizeof dir, "%s\\modstore", saves);
    CreateDirectoryA(saves, NULL);
    CreateDirectoryA(dir, NULL);
    snprintf(path, sizeof path, "%s\\playtime.txt", dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    snprintf(bad, sizeof bad, "%s.bad", path);
    if (!load()) return;
    counting = 1;
    say(total_ms);
    const HANDLE t = CreateThread(NULL, 0, run, NULL, 0, NULL);
    if (t) CloseHandle(t);
}
#else
uint64_t hos_playtime_seconds(void) { return 0; }
void hos_playtime_start(void) {}
#endif
