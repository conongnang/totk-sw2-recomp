/* The software keyboard's answer, without guest memory (nn_swkbd.c; tests/test_swkbd_answer.py): the ShowKeyboardArg's
   offsets, the UTF-8 / UTF-16 conversions, the disabled-key filter and the text the host answers with.

   Taken from TotK Recomp (github.com/valentderah/totk-pc-recomp at 95d97d4): runtime/swkbd.c (the offsets for SDK 20.5,
   the conversions, swkbd_allowed, clean, the default-name rule and the result code), clean's surrogate rules as at
   62b4b1b1. Its own notices:
     Copyright (c) 2026 Valiantsin Dzerakh (TotK Recomp)
     Adapted from MacNativeGames games/totk/runtime/swkbd_host.c @ b75be8cf (MIT, Copyright (c) 2026 MacNativeGames
     contributors): the ShowKeyboardArg offsets, the UTF-8/UTF-16 conversions, the disabled-key filter and the result
     codes.

   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
   documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
   persons to whom the Software is furnished to do so, subject to the following conditions:
   The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
   Software.
   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
   WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
   COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Changes here: no window (the answer is HOS_SWKBD_ANSWER, the game's initial text or the default name, confirmed at
   once), the default name fixed in English, and the encoding of the answer into the game's String a function of its own
   so a test can hold it. */
#ifndef SWKBD_ANSWER_H
#define SWKBD_ANSWER_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* KeyboardConfig (0x518 bytes in SDK 20.5), then the work buffer {pointer, size} */
enum {
    SWKBD_TYPE = 0x00, SWKBD_DISABLED = 0x1c, SWKBD_MAX_LEN = 0x3ac, SWKBD_MIN_LEN = 0x3b0, SWKBD_UTF8 = 0x3bd,
    SWKBD_INIT_OFF = 0x3c0, SWKBD_INIT_LEN = 0x3c4, SWKBD_ARG_WORK = 0x518, SWKBD_ARG_SIZE = 0x528,
    SWKBD_TYPE_NUMPAD = 1, SWKBD_RESULT_CANCELED = 0x29f,
    SWKBD_MAX_UNITS = 500,                      /* (the applet's longest text, as SetInitialText's bound) */
    SWKBD_OUT_MAX = SWKBD_MAX_UNITS * 4 + 4,    /* (the longest answer in either encoding, with its terminator) */
};
#define SWKBD_DEFAULT_NAME "Horse"

typedef struct {
    uint16_t text[SWKBD_MAX_UNITS + 1];
    size_t len;
    int confirmed, min_len, max_len, numeric;
    uint32_t disabled;
    const char *from;   /* (for the log: "HOS_SWKBD_ANSWER", "the game's initial text", "the default name") */
} SwkbdAnswer;

static inline uint32_t swkbd_rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

/* UTF-16 (n units) -> NUL-terminated UTF-8 in cap bytes, cut at a character boundary. Returns the bytes written. */
static inline size_t swkbd_utf16_to_utf8(const uint16_t *s, size_t n, char *out, size_t cap) {
    size_t o = 0;
    if (!cap) return 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t c = s[i];
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < n && s[i + 1] >= 0xdc00 && s[i + 1] < 0xe000)
            c = 0x10000 + ((c - 0xd800) << 10) + (s[++i] - 0xdc00);
        else if (c >= 0xd800 && c < 0xe000) c = 0xfffd;
        char b[4];
        size_t k;
        if (c < 0x80) { b[0] = (char)c; k = 1; }
        else if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3f)); k = 2; }
        else if (c < 0x10000) { b[0] = (char)(0xe0 | c >> 12); b[1] = (char)(0x80 | ((c >> 6) & 0x3f)); b[2] = (char)(0x80 | (c & 0x3f)); k = 3; }
        else { b[0] = (char)(0xf0 | c >> 18); b[1] = (char)(0x80 | ((c >> 12) & 0x3f)); b[2] = (char)(0x80 | ((c >> 6) & 0x3f)); b[3] = (char)(0x80 | (c & 0x3f)); k = 4; }
        if (o + k + 1 > cap) break;
        memcpy(out + o, b, k);
        o += k;
    }
    out[o] = 0;
    return o;
}

/* UTF-8 -> UTF-16, at most cap units (a character that does not fit whole is dropped); bad bytes become U+FFFD. */
static inline size_t swkbd_utf8_to_utf16(const char *s, uint16_t *out, size_t cap) {
    const unsigned char *p = (const unsigned char *)s;
    size_t n = 0;
    while (*p) {
        uint32_t c;
        int k;
        if (*p < 0x80) { c = *p; k = 0; }
        else if ((*p & 0xe0) == 0xc0) { c = *p & 0x1f; k = 1; }
        else if ((*p & 0xf0) == 0xe0) { c = *p & 0x0f; k = 2; }
        else if ((*p & 0xf8) == 0xf0) { c = *p & 0x07; k = 3; }
        else { c = 0xfffd; k = 0; }
        p++;
        for (int i = 0; i < k; i++, p++) {
            if ((*p & 0xc0) != 0x80) { c = 0xfffd; break; }
            c = c << 6 | (*p & 0x3f);
        }
        if (c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) c = 0xfffd;
        if (c >= 0x10000) {
            if (n + 2 > cap) break;
            out[n++] = (uint16_t)(0xd800 + ((c - 0x10000) >> 10));
            out[n++] = (uint16_t)(0xdc00 + ((c - 0x10000) & 0x3ff));
        } else {
            if (n + 1 > cap) break;
            out[n++] = (uint16_t)c;
        }
    }
    return n;
}

/* Whether the applet lets this unit through. Disabled-key bits as the applet's: 1 space, 2 '@', 3 '%', 4 '/', 5 '\',
   6 digits. */
static inline int swkbd_allowed(uint16_t c, uint32_t disabled, int digits_only) {
    const int digit = c >= '0' && c <= '9';
    if (digits_only && !digit) return 0;
    if (c < 0x20 || c == 0x7f) return 0;
    if ((disabled & 1u << 1 && c == ' ') || (disabled & 1u << 2 && c == '@') || (disabled & 1u << 3 && c == '%')) return 0;
    if ((disabled & 1u << 4 && c == '/') || (disabled & 1u << 5 && c == '\\') || (disabled & 1u << 6 && digit)) return 0;
    return 1;
}

/* Drop disallowed units and keep at most max without splitting a surrogate pair. Half a pair alone is no character and
   goes; a digits-only keyboard takes no pair. */
static inline size_t swkbd_clean(uint16_t *t, size_t n, size_t max, uint32_t disabled, int digits_only) {
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        if (t[i] >= 0xd800 && t[i] < 0xe000) {
            if (t[i] >= 0xdc00 || i + 1 == n || t[i + 1] < 0xdc00 || t[i + 1] >= 0xe000) continue;
            if (digits_only) { i++; continue; }
            if (o + 2 > max) break;
            t[o++] = t[i];
            t[o++] = t[++i];
        } else if (swkbd_allowed(t[i], disabled, digits_only)) {
            if (o == max) break;
            t[o++] = t[i];
        }
    }
    return o;
}

/* The answer to a ShowKeyboardArg (the config's first 0x528 bytes at arg): forced (HOS_SWKBD_ANSWER, NULL when unset;
   "<cancel>" cancels), else the game's initial text (initial, n units; NULL for none), else the default name; then the
   disabled keys dropped and cut to the length asked. Too short for the minimum length cancels. */
static inline void swkbd_answer(const uint8_t *arg, const uint16_t *initial, size_t n_initial, const char *forced, SwkbdAnswer *a) {
    memset(a, 0, sizeof *a);
    const int32_t max_len = (int32_t)swkbd_rd32(arg + SWKBD_MAX_LEN), min_len = (int32_t)swkbd_rd32(arg + SWKBD_MIN_LEN);
    a->max_len = max_len <= 0 || max_len > SWKBD_MAX_UNITS ? SWKBD_MAX_UNITS : max_len;
    a->min_len = min_len < 0 ? 0 : min_len > a->max_len ? a->max_len : min_len;
    a->numeric = swkbd_rd32(arg + SWKBD_TYPE) == SWKBD_TYPE_NUMPAD;
    a->disabled = swkbd_rd32(arg + SWKBD_DISABLED);
    a->confirmed = 1;
    size_t n = 0;
    if (forced && *forced) {
        a->from = "HOS_SWKBD_ANSWER";
        if (!strcmp(forced, "<cancel>")) { a->confirmed = 0; return; }
        n = swkbd_utf8_to_utf16(forced, a->text, SWKBD_MAX_UNITS);
    } else if (initial && n_initial) {
        a->from = "the game's initial text";
        while (n < n_initial && n < SWKBD_MAX_UNITS && initial[n]) { a->text[n] = initial[n]; n++; }
    }
    if (!n && !(forced && *forced)) {
        a->from = "the default name";
        n = swkbd_utf8_to_utf16(a->numeric ? "0" : SWKBD_DEFAULT_NAME, a->text, SWKBD_MAX_UNITS);
    }
    n = swkbd_clean(a->text, n, (size_t)a->max_len, a->disabled, a->numeric);
    a->text[n] = 0;
    a->len = n;
    if ((int)n < a->min_len) a->confirmed = 0, a->len = 0, a->text[0] = 0;
}

/* The answer in the game's String of size bytes: UTF-8 or UTF-16, always terminated, cut at a character. Returns the
   bytes to write (the terminator included), 0 when nothing fits. */
static inline size_t swkbd_encode(const SwkbdAnswer *a, int utf8, uint8_t *out, size_t size) {
    if (utf8) {
        if (!size) return 0;
        return swkbd_utf16_to_utf8(a->text, a->len, (char *)out, size) + 1;
    }
    const size_t units = size / 2;
    if (!units) return 0;
    size_t n = a->len < SWKBD_MAX_UNITS ? a->len : SWKBD_MAX_UNITS;
    if (n > units - 1) {
        n = units - 1;
        if (n && a->text[n - 1] >= 0xd800 && a->text[n - 1] < 0xdc00) n--;
    }
    memcpy(out, a->text, n * 2);
    out[n * 2] = out[n * 2 + 1] = 0;
    return n * 2 + 2;
}
#endif
