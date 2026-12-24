// The game's file that cannot be read (tests/test_romfs_unreadable.py): host/romfs.c and host/romfs_index.c as they are,
// over a made-up .nup and its index, and host/nn_fs.c's part that says it (cut/unreadable.inc), the message box counted.
#include "mini_check.h"
#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
extern "C" {
#include "romfs.h"
#include "romfs_index.h"
const char *hos_romfs_dir = "no-such-folder";
HosRomfsIndex *hos_romfs_index;
static size_t decodes_to;   // (the zstd decoder's answer)
size_t hos_zs_frame(void *, size_t, const void *, size_t) { return decodes_to; }
size_t hos_zs_frame_head(void *, size_t, const void *, size_t) { return (size_t)-1; }
void hos_log(const char *fmt, ...);
}
static std::string logged;
void hos_log(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    logged += std::string(line) + "\n";
}
static int said(const std::string &what) {
    int n = 0;
    for (size_t at = 0; (at = logged.find(what, at)) != std::string::npos; at += what.size()) n++;
    return n;
}
static int env_on(const char *name) { const char *v = getenv(name); return v && *v && *v != '0'; }
static volatile LONG boxes;
static std::string box;
static DWORD box_thread;
static int box_shown(const char *text) { box = text, box_thread = GetCurrentThreadId(), InterlockedIncrement(&boxes); return 1; }
#undef MessageBoxA
#define MessageBoxA(w, text, title, flags) box_shown(text)
extern "C" {
#include "unreadable.inc"
}
static LONG boxes_after_a_wait(LONG want) {
    for (int i = 0; i < 200 && boxes < want; i++) Sleep(10);
    Sleep(50);
    return boxes;
}

static void le(std::string &to, uint64_t v, int n) { for (; n--; v >>= 8) to += (char)(v & 255); }
static void write_file(const std::string &path, const std::string &data) {
    FILE *f = fopen(path.c_str(), "wb");
    fwrite(data.data(), 1, data.size(), f), fclose(f);
}

// (one case: what is logged and told is counted a run)
TEST_CASE("the game's file unreadable: the log says where and why, the player is told once") {
    const std::string nup = std::string("NUP\x01", 4) + std::string(252, 'n'), names = "packed.binraw.bin", path = "game.nup";
    write_file(path, nup);
    std::string idx = "LSRI";
    le(idx, 1, 4), le(idx, 2, 4), le(idx, 0, 4), le(idx, nup.size(), 8);
    idx += nup.substr(0x18, 32);
    le(idx, path.size(), 4), le(idx, names.size(), 4);
    idx += path;
    idx.resize((idx.size() + 7) / 8 * 8);
    le(idx, 200, 8), le(idx, 3, 8), le(idx, 12, 8), le(idx, 0, 4), le(idx, 10, 2), le(idx, 1, 2);   // packed.bin, a zstd frame
    le(idx, 160, 8), le(idx, 3, 8), le(idx, 3, 8), le(idx, 10, 4), le(idx, 7, 2), le(idx, 0, 2);    // raw.bin
    write_file("romfs.idx", idx + names);
    char why[512] = "", buf[8];
    hos_romfs_index = hos_romfs_index_open("romfs.idx", why, sizeof why);
    CHECK(hos_romfs_index);
    if (!hos_romfs_index) { std::printf("%s\n", why); return; }

    HosRomfsFile *raw = hos_romfs_open("raw.bin");
    CHECK(raw && hos_romfs_file_read(raw, 1, buf, 8) == 2 && hos_romfs_file_read(raw, 3, buf, 8) == 0);
    decodes_to = 3;
    HosRomfsFile *packed = hos_romfs_open("packed.bin");
    CHECK(packed != nullptr);
    hos_romfs_file_close(packed);
    CHECK(logged.empty());

    // no memory to decode a frame: not the file's fault, the log alone (a frame of another size is not kept from before)
    hos_romfs_index_close(hos_romfs_index);
    idx.replace(idx.size() - 64 + 16, 1, std::string(1, (char)11));   // (packed.bin's stored size, so the copy kept is not it)
    write_file("romfs.idx", idx + names);
    hos_romfs_index = hos_romfs_index_open("romfs.idx", why, sizeof why);
    CHECK(hos_romfs_index);
    if (!hos_romfs_index) { std::printf("%s\n", why); return; }
    decodes_to = (size_t)-2;
    CHECK(!hos_romfs_open("packed.bin"));
    CHECK(said("(11 bytes at 200): there was no memory for it") == 1 && boxes_after_a_wait(0) == 0);

    // a headless run has nobody to tell
    _putenv("HOS_HEADLESS=1");
    decodes_to = (size_t)-1;
    CHECK(!hos_romfs_open("packed.bin"));
    CHECK(said("(11 bytes at 200): the data there is damaged") == 1 && boxes_after_a_wait(0) == 0);
    _putenv("HOS_HEADLESS=");

    // the system refuses a read (another program's lock on that part): the place, the system's error, and the player told
    const HANDLE other = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    OVERLAPPED at = {};
    at.Offset = 160;
    CHECK(LockFileEx(other, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 64, 0, &at));
    CHECK(hos_romfs_file_read(raw, 1, buf, 2) == -1);
    CHECK(said("(2 bytes at 161): another program has that part of the file locked (error 33)") == 1);
    CHECK(boxes_after_a_wait(1) == 1);
    CHECK(box.find("another program has that part of the file locked") != std::string::npos && box_thread != GetCurrentThreadId());
    // (a zstd-stored file: read whole at its open)
    CHECK(!hos_romfs_open("packed.bin") && said("(11 bytes at 200): another program") == 1);
    // a game that asks again and again: told once, and a line now and then
    for (int i = 0; i < 1000; i++) hos_romfs_file_read(raw, 1, buf, 2);
    CHECK(boxes_after_a_wait(1) == 1);
    CHECK(said("another program has that part") >= 8 && said("another program has that part") < 16);
    CloseHandle(other);
}

TEST_CASE("whose fault a refused read is, and the player's text whole") {
    auto fault = [](int windows, unsigned long error) { int whose = -1; game_file_fault(windows, error, &whose); return whose; };
    for (unsigned long e : {23, 27, 30, 31, 121, 483, 1117, 1392}) CHECK(fault(1, e) == FAULT_DRIVE);
    for (unsigned long e : {21, 433, 1006, 1167}) CHECK(fault(1, e) == FAULT_AWAY);
    for (unsigned long e : {6, 8, 14, 87, 995, 998, 1450, 1453, 1455, 1816}) CHECK(fault(1, e) == FAULT_OURS);
    for (unsigned long e : {5, 59, 64, 225, 1393, 99999}) CHECK(fault(1, e) == FAULT_OTHER);
    CHECK(fault(0, 5) == FAULT_DRIVE && fault(0, 19) == FAULT_AWAY && fault(0, 12) == FAULT_OURS && fault(0, 116) == FAULT_OTHER);
    auto says = [](unsigned long error, const char *what) {
        char out[sizeof told_text];
        game_file_text(out, sizeof out, 1, error);
        CHECK(out[strlen(out) - 1] == '.');   // (not cut short)
        return strstr(out, what) != nullptr;
    };
    CHECK(says(23, "a read failed its data check (error 23)") && says(23, "profile.json") && !says(23, "is damaged"));
    CHECK(says(1167, "Reconnect the drive") && says(ROMFS_DAMAGED, "Dump the game again") && !says(ROMFS_DAMAGED, "error"));
    CHECK(says(59, "Close any program that may be using the file"));
}
int main() { return mini_check::run_all(); }
