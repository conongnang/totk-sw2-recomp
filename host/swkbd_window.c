/* The text entry window of nn::swkbd::ShowKeyboard: on the console the call starts the keyboard applet over the game and
   returns the player's text; here it opens a window of the host's over the game's (TotK: naming a horse at a stable).

   Why a window of its own, and not the Insert menu's text field: the call blocks the guest thread that made it, in the
   middle of a frame. The menu and the mods' screens are drawn at the game's presents and run on its main thread, so while
   the call waits neither can be counted on to appear or to hear a key. This window has its own thread and message loop and
   draws with GDI: it needs no frame of the game's, and changes nothing of the renderer's. The game's fullscreen is a
   borderless window, so an owned window lies over it there as over a window.

   What it is: the text, and below it a grid of keys (host/swkbd_field.h). The keyboard types (Enter OK, Esc cancel, Ctrl+V
   paste), the mouse clicks the keys, and a controller moves on them with the D-pad or the left stick: the button bound to A
   types, B deletes, L is Shift, Plus is OK. The keys that are no character wear signs instead of words, so there is
   nothing to translate. The keyboard counts by the Controls page's Keyboard row, as it does in the menu (Steam Input's
   desktop layout sends a controller's A as Enter too).

   The game's window takes no click while this one is up (as under any dialog), and the game gets no input until what closed
   it is let go again (hos_input_held). A quit ends the wait first, with a cancel: rx_close_asked waits for frames, and the
   frame waits for this. The audio and the renderer have threads of their own and are not held.

   Pause in background: this window is the game's process, so the game counts as in front. With the player in another window
   the game's thread waits here already, and the text waits with it.

   After TotK Recomp's runtime/swkbd_win.c and runtime/swkbd_sdl.c (github.com/valentderah/totk-pc-recomp at dec303ba, MIT,
   LICENSE-MIT; Copyright (c) 2026 Valiantsin Dzerakh): the owned window with its owner disabled and enabled again before the
   window goes, the timer that polls the controller, inputs counting once let go, and the grid of keys for a controller.
   Written anew: its text field is an EDIT control there.

   HOS_SWKBD_WINDOW=0: no window, the game's initial text or the default name confirmed at once, as before.
   HOS_SWKBD_SHOW=<seconds>: opens it once, that long after the first frame, with TotK's limits for a horse's name; the
   answer is only logged. tests/test_swkbd_field.py */
#include "hos.h"
#include "swkbd_window.h"
#ifdef _WIN32
#include "../game/game.h"      /* (game_binding: the Switch's A and B on the controller) */
#include "swkbd_field.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <stdlib.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

void *hos_window_handle(void);                          /* display.c: the game's window, NULL for none */
uint64_t hos_pads_now(int front, uint64_t before);      /* nn_hid.c */
int hos_keyboard_counts(int vk);
void rx_option_set(int id, int value);

enum { TICK_MS = 16, RELEASE_MS = 1500 };   /* (the controller's polls; the longest wait for what closed the window to be let go) */

static struct {
    SwkbdField f;
    HWND owner, w;
    HANDLE done;             /* (the answer is in: the guest thread goes on) */
    int result;              /* (SWKBD_OK or SWKBD_CANCEL, 0 while open) */
    int failed;              /* (no window could be made) */
    int quiet;               /* (a run opened behind the window in front: this one takes no focus either) */
    int cell, margin, field_h, width, height;   /* (pixels) */
    HFONT font, big;
    uint8_t down[256];       /* (the keys pressed here: a key held as the window opened types nothing) */
    POINT mouse;
} kb;
static volatile LONG kb_open, kb_closing;

int hos_swkbd_open(void) { return __atomic_load_n(&kb_open, __ATOMIC_ACQUIRE) != 0; }

void hos_swkbd_close_asked(void) {
    __atomic_store_n(&kb_closing, 1, __ATOMIC_RELEASE);   /* (the window's next tick sees it) */
}

static int in_front(void) {
    HWND w = GetForegroundWindow();
    return w && (w == kb.w || w == kb.owner);
}

/* The sizes from the game's picture, so the text reads from as far as the game's own */
static void layout(int owner_w, int owner_h) {
    int cell = owner_h / 13;
    if (cell * (SWKBD_COLS + 1) > owner_w) cell = owner_w / (SWKBD_COLS + 1);
    kb.cell = cell < 28 ? 28 : cell;
    kb.margin = kb.cell / 2;
    kb.field_h = kb.cell * 5 / 4;
    kb.width = kb.cell * SWKBD_COLS + kb.margin * 2;
    kb.height = kb.margin * 3 + kb.field_h + kb.cell * SWKBD_ROWS;
}
static RECT cell_rect(int row, int col) {
    const int wide = row == SWKBD_ROWS - 1, x = kb.margin + (wide ? col / 2 * 2 : col) * kb.cell,
              y = kb.margin * 2 + kb.field_h + row * kb.cell, gap = kb.cell / 16 + 1;
    const RECT r = {x + gap, y + gap, x + kb.cell * (wide ? 2 : 1) - gap, y + kb.cell - gap};
    return r;
}
static int cell_at(int x, int y, int *row, int *col) {
    x -= kb.margin, y -= kb.margin * 2 + kb.field_h;
    if (x < 0 || y < 0 || x >= kb.cell * SWKBD_COLS || y >= kb.cell * SWKBD_ROWS) return 0;
    *row = y / kb.cell, *col = x / kb.cell;
    return 1;
}

static void fill(HDC dc, RECT r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}
/* The whole window drawn into dc (width x height at 0, 0) */
static void draw(HDC dc) {
    static const wchar_t *const signs[5] = {L"\x21e7", L"\x2423", L"\x232b", L"\x2715", L"\x2713"};   /* (Shift, Space, Delete, Cancel, OK) */
    const COLORREF back = RGB(24, 27, 31), key = RGB(48, 53, 60), chosen = RGB(233, 214, 150), white = RGB(240, 240, 236),
                   dim = RGB(98, 104, 112), dark = RGB(20, 20, 18), on = RGB(92, 98, 78);
    const RECT all = {0, 0, kb.width, kb.height};
    const RECT field = {kb.margin, kb.margin, kb.width - kb.margin, kb.margin + kb.field_h};
    fill(dc, all, back);
    fill(dc, field, dark);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, white);
    SelectObject(dc, kb.big);
    RECT t = field;
    t.left += kb.cell / 3, t.right -= kb.cell * 2;
    SIZE size = {0, 0};
    GetTextExtentPoint32W(dc, (const wchar_t *)kb.f.text, (int)kb.f.len, &size);
    const int room = t.right - t.left, shift = size.cx > room ? size.cx - room : 0;   /* (a long text: its end) */
    const int saved = SaveDC(dc);
    IntersectClipRect(dc, t.left, t.top, t.right + 4, t.bottom);
    ExtTextOutW(dc, t.left - shift, t.top + (kb.field_h - size.cy) / 2, 0, NULL, (const wchar_t *)kb.f.text, (UINT)kb.f.len, NULL);
    RestoreDC(dc, saved);
    const int caret = t.left + size.cx - shift + 1;
    const RECT bar = {caret, field.top + kb.field_h / 5, caret + kb.cell / 20 + 1, field.bottom - kb.field_h / 5};
    fill(dc, bar, chosen);
    SelectObject(dc, kb.font);
    SetTextColor(dc, dim);
    wchar_t count[32];
    wsprintfW(count, L"%d/%d", (int)kb.f.len, kb.f.max_len);
    RECT n = field;
    n.right -= kb.cell / 4;
    DrawTextW(dc, count, -1, &n, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    for (int row = 0; row < SWKBD_ROWS; row++)
        for (int col = 0; col < SWKBD_COLS; col += row == SWKBD_ROWS - 1 ? 2 : 1) {
            const int last = row == SWKBD_ROWS - 1;
            const int here = row == kb.f.row && (last ? col / 2 == kb.f.col / 2 : col == kb.f.col);
            const int works = swkbd_cell_works(&kb.f, row, col), held = last && !col && kb.f.shift;
            RECT r = cell_rect(row, col);
            fill(dc, r, here ? chosen : held ? on : key);
            SetTextColor(dc, !works ? dim : here ? dark : white);
            wchar_t one[2] = {0, 0};
            if (!last) one[0] = swkbd_cell_char(&kb.f, row, col);
            DrawTextW(dc, last ? signs[col / 2] : one, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
}
static void paint(HWND w) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps), mem = CreateCompatibleDC(dc);
    HBITMAP bits = CreateCompatibleBitmap(dc, kb.width, kb.height);
    if (mem && bits) {
        HGDIOBJ was = SelectObject(mem, bits), font = GetCurrentObject(mem, OBJ_FONT);
        draw(mem);
        BitBlt(dc, 0, 0, kb.width, kb.height, mem, 0, 0, SRCCOPY);
        SelectObject(mem, font);
        SelectObject(mem, was);
    }
    if (bits) DeleteObject(bits);
    if (mem) DeleteDC(mem);
    EndPaint(w, &ps);
}

/* What an input did, shown and heard; a done text ends the message loop */
static void did(int what) {
    if (what == SWKBD_REFUSED) MessageBeep(MB_OK);
    if (what == SWKBD_OK || what == SWKBD_CANCEL) kb.result = what;
    if (what != SWKBD_NOTHING) InvalidateRect(kb.w, NULL, FALSE);
}
static void paste(void) {
    if (!OpenClipboard(kb.w)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const uint16_t *t = h ? (const uint16_t *)GlobalLock(h) : NULL;
    if (t) {
        const size_t most = GlobalSize(h) / 2;
        size_t n = 0;
        while (n < most && n < SWKBD_MAX_UNITS && t[n]) n++;
        did(swkbd_field_put(&kb.f, t, n));
        GlobalUnlock(h);
    }
    CloseClipboard();
}
/* The controller's A and B: where the player bound them when those are face buttons, as the Insert menu has them
   (gpu/vk/vk_ui_keys.h confirm_back) */
static void confirm_back(int *confirm, int *back) {
    const int a = game_binding(HOS_BIND_PAD, HOS_SW_A, 0), b = game_binding(HOS_BIND_PAD, HOS_SW_B, 0);
    *confirm = a >= HOS_PAD_SOUTH && a <= HOS_PAD_NORTH ? a : HOS_PAD_SOUTH;
    *back = b >= HOS_PAD_SOUTH && b <= HOS_PAD_NORTH && b != *confirm ? b : *confirm == HOS_PAD_EAST ? HOS_PAD_SOUTH : HOS_PAD_EAST;
}
static uint64_t pads_ways;   /* (the inputs at the last poll: the stick's ways are held by them) */
static void tick(void) {
    if (__atomic_load_n(&kb_closing, __ATOMIC_ACQUIRE)) {
        kb.result = SWKBD_CANCEL;
        return;
    }
    int confirm, back;
    confirm_back(&confirm, &back);
    pads_ways = hos_pads_now(in_front(), pads_ways);
    did(swkbd_field_pad(&kb.f, pads_ways, hos_now_ns(), confirm, back));
}

static LRESULT CALLBACK kb_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    int row, col;
    switch (msg) {
    case WM_PAINT: paint(w); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: tick(); return 0;
    case WM_CLOSE: did(SWKBD_CANCEL); return 0;   /* (Alt+F4 here: the text's, not the game's) */
    case WM_KEYDOWN:
        if (wp == VK_RETURN && !(lp & (1 << 30))) did(swkbd_field_confirm(&kb.f));
        else if (wp == VK_ESCAPE && !(lp & (1 << 30))) did(SWKBD_CANCEL);
        else if (wp == VK_BACK) did(swkbd_field_delete(&kb.f));
        else if (wp == 'V' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && !(lp & (1 << 30))) paste();
        return 0;
    case WM_CHAR:
        if (wp >= 0x20 && wp != 0x7f) did(swkbd_field_unit(&kb.f, (uint16_t)wp));
        return 0;
    case WM_MOUSEMOVE: {   /* (the cell under the mouse is the chosen one, once the mouse really moves) */
        const POINT at = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if ((at.x != kb.mouse.x || at.y != kb.mouse.y) && cell_at(at.x, at.y, &row, &col) && (row != kb.f.row || col != kb.f.col))
            kb.f.row = row, kb.f.col = col, did(SWKBD_CHANGED);
        kb.mouse = at;
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        if (cell_at(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), &row, &col)) {
            kb.f.row = row, kb.f.col = col;
            did(swkbd_field_press(&kb.f, row, col));
        }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

static HFONT font_of(int height) {
    return CreateFontW(-height, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}
/* Until the inputs that closed the window are let go: a held one would be the game's next press */
static void wait_released(void) {
    static const int keys[] = {VK_RETURN, VK_ESCAPE, VK_LBUTTON, VK_MENU};
    for (int ms = 0; ms < RELEASE_MS; ms += TICK_MS) {
        int held = hos_pads_now(in_front(), 0) != 0;
        for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) held |= (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
        if (!held || __atomic_load_n(&kb_closing, __ATOMIC_ACQUIRE)) return;
        Sleep(TICK_MS);
    }
}

static DWORD WINAPI kb_main(void *arg) {
    (void)arg;
    {   /* (pixels as the game's window has them: host/display.c dpi_aware_thread) */
        typedef void *(WINAPI * SetCtx)(void *);
        SetCtx set = (SetCtx)(void *)GetProcAddress(GetModuleHandleA("user32.dll"), "SetThreadDpiAwarenessContext");
        if (set && !env_on("HOS_DPI_UNAWARE")) set((void *)(intptr_t)-4);
    }
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = kb_proc;
    wc.style = CS_DBLCLKS | CS_DROPSHADOW;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"LongshotTextEntry";
    RegisterClassW(&wc);   /* (the second time it is there already: CreateWindow says if it is not) */
    RECT c = {0, 0, 0, 0};
    GetClientRect(kb.owner, &c);
    POINT at = {0, 0};
    ClientToScreen(kb.owner, &at);
    if (IsIconic(kb.owner) || c.right < 64 || c.bottom < 64) {   /* (minimised: over the middle of the screen when it is back) */
        at.x = at.y = 0;
        c.right = GetSystemMetrics(SM_CXSCREEN), c.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    layout(c.right, c.bottom);
    kb.font = font_of(kb.cell * 9 / 20);
    kb.big = font_of(kb.cell * 7 / 10);
    kb.w = CreateWindowExW(kb.quiet ? WS_EX_NOACTIVATE : 0, L"LongshotTextEntry", L"TotK NS2E", WS_POPUP,
                           at.x + (c.right - kb.width) / 2, at.y + (c.bottom - kb.height) / 2, kb.width, kb.height, kb.owner,
                           NULL, inst, NULL);
    if (!kb.w || !SetTimer(kb.w, 1, TICK_MS, NULL)) {
        hos_log("swkbd: the text entry window could not be made (error %lu)", (unsigned long)GetLastError());
        if (kb.w) DestroyWindow(kb.w);
        kb.failed = 1;
        SetEvent(kb.done);
        return 0;
    }
    const int front = !kb.quiet && in_front();   /* (the player in another window: not taken from there) */
    GetCursorPos(&kb.mouse);
    ScreenToClient(kb.w, &kb.mouse);
    if (!kb.quiet) EnableWindow(kb.owner, FALSE);
    ShowWindow(kb.w, front ? SW_SHOW : SW_SHOWNOACTIVATE);
    if (front) SetForegroundWindow(kb.w), SetFocus(kb.w);
    MSG m;
    while (!kb.result && GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) {
            const unsigned vk = (unsigned)m.wParam & 255;
            if ((m.lParam & (1 << 30)) && !kb.down[vk]) continue;   /* (held since before: the key Link walked with) */
            kb.down[vk] = 1;
            if (m.message == WM_KEYDOWN && !hos_keyboard_counts((int)vk)) continue;   /* (Alt+F4 always) */
        } else if (m.message == WM_KEYUP || m.message == WM_SYSKEYUP) {
            kb.down[m.wParam & 255] = 0;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (!kb.result) kb.result = SWKBD_CANCEL;
    if (__atomic_load_n(&kb_closing, __ATOMIC_ACQUIRE)) {
        /* (the game's window is closing, its thread busy with that: the game goes on first, and nothing here waits for it) */
        SetEvent(kb.done);
        ShowWindowAsync(kb.w, SW_HIDE);
        return 0;
    }
    const int was_front = GetForegroundWindow() == kb.w;
    if (!kb.quiet) EnableWindow(kb.owner, TRUE);   /* (before the window goes, or Windows gives the focus to another program) */
    if (was_front) SetForegroundWindow(kb.owner);
    DestroyWindow(kb.w);
    DeleteObject(kb.font);
    DeleteObject(kb.big);
    wait_released();
    SetEvent(kb.done);
    return 0;
}

static int ask(SwkbdAnswer *a, int shown_by_switch) {
    const char *play = getenv("HOS_INPUT_PLAY");
    const int quiet = env_on("HOS_WINDOW_NOACTIVATE");
    HWND owner = (HWND)hos_window_handle();
    /* (no one to answer in a run with no window, a recording's or one opened behind the player's other windows) */
    if (!env_on_or("HOS_SWKBD_WINDOW", 1) || env_on("HOS_HEADLESS") || (play && *play) || (quiet && !shown_by_switch) ||
        !owner || !IsWindowVisible(owner) || __atomic_load_n(&kb_closing, __ATOMIC_ACQUIRE))
        return 0;
    if (InterlockedCompareExchange(&kb_open, 1, 0)) return 0;   /* (one at a time: the state is one) */
    HANDLE done = kb.done ? kb.done : CreateEventA(NULL, FALSE, FALSE, NULL);
    memset(&kb, 0, sizeof kb);
    kb.done = done, kb.owner = owner, kb.quiet = quiet;
    swkbd_field_start(&kb.f, a);
    HANDLE thread = done ? CreateThread(NULL, 0, kb_main, NULL, 0, NULL) : NULL;
    int answered = 0;
    if (thread) {
        CloseHandle(thread);
        hos_log("swkbd: the text entry window is open (%d-%d units)", a->min_len, a->max_len);
        const int64_t from = hos_now_ns();
        const int away = hos_vcore_away();
        WaitForSingleObject(done, INFINITE);
        if (away) hos_vcore_back();
        rx_option_set(HOS_OPT_BACKGROUND_PAUSED, 1);   /* (the frame across the wait is no frame: background_pause.c) */
        answered = !kb.failed;
        if (answered) {
            a->confirmed = kb.result == SWKBD_OK;
            a->len = a->confirmed ? kb.f.len : 0;
            memcpy(a->text, kb.f.text, a->len * sizeof a->text[0]);
            a->text[a->len] = 0;
            a->from = "typed by the player";
            hos_log("swkbd: the text entry window closed after %.1f s (%s)", (double)(hos_now_ns() - from) / 1e9,
                    a->confirmed ? "confirmed" : __atomic_load_n(&kb_closing, __ATOMIC_ACQUIRE) ? "the game is closing" : "cancelled");
        }
    }
    __atomic_store_n(&kb_open, 0, __ATOMIC_RELEASE);
    return answered;
}
int hos_swkbd_window(SwkbdAnswer *a) { return ask(a, 0); }

void hos_swkbd_show_point(void) {
    static int64_t at = -1;   /* (0: no, or done) */
    if (!at) return;
    if (at < 0) {
        const int s = env_int("HOS_SWKBD_SHOW", 0);
        at = s > 0 ? hos_now_ns() + s * 1000000000LL : 0;
        return;
    }
    if (hos_now_ns() < at) return;
    at = 0;
    SwkbdAnswer a;
    memset(&a, 0, sizeof a);
    a.max_len = 9, a.disabled = 1u << 2 | 1u << 3 | 1u << 5;   /* (TotK's for a horse: '@' '%' '\') */
    char shown[SWKBD_MAX_UNITS * 3 + 1];
    if (!ask(&a, 1)) {
        hos_log("swkbd: HOS_SWKBD_SHOW: no window to show it in");
        return;
    }
    swkbd_utf16_to_utf8(a.text, a.len, shown, sizeof shown);
    hos_log("swkbd: HOS_SWKBD_SHOW: \"%s\" (%s; the game was not told)", shown, a.confirmed ? "confirmed" : "cancelled");
}
#else   /* (no window of the kind here yet: the caller's own answer, as before) */
int hos_swkbd_window(SwkbdAnswer *a) { (void)a; return 0; }
int hos_swkbd_open(void) { return 0; }
void hos_swkbd_close_asked(void) {}
void hos_swkbd_show_point(void) {}
#endif
