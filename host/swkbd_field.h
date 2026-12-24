/* The text entry window's state without the window (host/swkbd_window.c; tests/test_swkbd_field.py): the text typed so
   far, the grid of keys a controller types on, and what a controller's inputs do to them.

   The grid is ten cells wide: four rows of characters, then five keys two cells wide (Shift, Space, Delete, Cancel, OK).
   The text only grows and shrinks at its end, so the keyboard, the mouse and the controller all edit the one text. */
#ifndef SWKBD_FIELD_H
#define SWKBD_FIELD_H
#include "swkbd_answer.h"
#include "../gpu/vk/vk_api.h"   /* (HOS_PAD_*) */

enum { SWKBD_COLS = 10, SWKBD_ROWS = 5 };
enum { SWKBD_KEY_SHIFT, SWKBD_KEY_SPACE, SWKBD_KEY_DELETE, SWKBD_KEY_CANCEL, SWKBD_KEY_OK };   /* (the last row's, two cells each) */
/* What an input did. Refused: it was the field's, and could not be done (a full text, a key the game disabled) */
enum { SWKBD_NOTHING, SWKBD_CHANGED, SWKBD_REFUSED, SWKBD_OK, SWKBD_CANCEL };

typedef struct {
    uint16_t text[SWKBD_MAX_UNITS + 1];
    size_t len;
    int min_len, max_len, numeric;
    uint32_t disabled;
    int row, col;       /* (the cell the controller is on) */
    int shift;          /* (the next letter is a capital: on for a name's first one, off after each letter) */
    uint16_t high;      /* (the first half of a pair, waiting for the second: the keyboard sends them apart) */
    uint64_t armed;     /* (the controller's inputs seen let go since the window opened: only these count) */
    uint64_t before;    /* (its inputs at the last look) */
    int64_t repeat_at;  /* (when a held move or delete is done again) */
} SwkbdField;

/* A field for ask (its limits; its text is what the field starts with) */
static inline void swkbd_field_start(SwkbdField *f, const SwkbdAnswer *ask) {
    memset(f, 0, sizeof *f);
    f->min_len = ask->min_len, f->max_len = ask->max_len, f->numeric = ask->numeric, f->disabled = ask->disabled;
    memcpy(f->text, ask->text, ask->len * sizeof f->text[0]);
    f->len = ask->len;
    f->row = f->numeric ? 0 : 1;
    f->shift = !f->len;
}

/* Units typed or pasted at the end: what the game disabled is dropped and the length asked is kept */
static inline int swkbd_field_put(SwkbdField *f, const uint16_t *units, size_t n) {
    uint16_t t[SWKBD_MAX_UNITS];
    const size_t room = f->max_len > (int)f->len ? (size_t)f->max_len - f->len : 0;
    size_t k = n < SWKBD_MAX_UNITS ? n : SWKBD_MAX_UNITS;
    memcpy(t, units, k * sizeof t[0]);
    k = swkbd_clean(t, k, room, f->disabled, f->numeric);
    if (!k) return SWKBD_REFUSED;
    memcpy(f->text + f->len, t, k * sizeof t[0]);
    f->len += k;
    f->text[f->len] = 0;
    f->shift = 0;
    return SWKBD_CHANGED;
}
/* One unit from the keyboard (WM_CHAR), a pair's halves one after the other */
static inline int swkbd_field_unit(SwkbdField *f, uint16_t c) {
    uint16_t pair[2] = {f->high, c};
    const int low = c >= 0xdc00 && c < 0xe000;
    f->high = 0;
    if (c >= 0xd800 && c < 0xdc00) return f->high = c, SWKBD_NOTHING;
    return low ? swkbd_field_put(f, pair, 2) : swkbd_field_put(f, &c, 1);
}
/* The last character taken off, both halves of a pair */
static inline int swkbd_field_delete(SwkbdField *f) {
    f->high = 0;
    if (!f->len) return SWKBD_REFUSED;
    f->len -= f->len > 1 && f->text[f->len - 1] >= 0xdc00 && f->text[f->len - 1] < 0xe000 ? 2 : 1;
    f->text[f->len] = 0;
    f->shift = !f->len;
    return SWKBD_CHANGED;
}
/* An empty text can be confirmed when the game asks for no least length: the game reads it as not named */
static inline int swkbd_field_confirm(const SwkbdField *f) { return (int)f->len < f->min_len ? SWKBD_REFUSED : SWKBD_OK; }

/* The character on a cell of the four upper rows, a capital with shift */
static inline uint16_t swkbd_cell_char(const SwkbdField *f, int row, int col) {
    static const char rows[SWKBD_ROWS - 1][SWKBD_COLS + 1] = {"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm-.!"};
    const char c = rows[row][col];
    return (uint16_t)(f->shift && c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
}
/* Whether a cell's key does anything here: a character the game disabled is drawn dim */
static inline int swkbd_cell_works(const SwkbdField *f, int row, int col) {
    if (row < SWKBD_ROWS - 1) return swkbd_allowed(swkbd_cell_char(f, row, col), f->disabled, f->numeric);
    if (col / 2 == SWKBD_KEY_SPACE) return swkbd_allowed(' ', f->disabled, f->numeric);
    if (col / 2 == SWKBD_KEY_SHIFT) return !f->numeric;
    if (col / 2 == SWKBD_KEY_OK) return (int)f->len >= f->min_len;
    return 1;
}
/* A cell pressed, by the controller or a click */
static inline int swkbd_field_press(SwkbdField *f, int row, int col) {
    if (row < SWKBD_ROWS - 1) {
        const uint16_t c = swkbd_cell_char(f, row, col);
        return swkbd_field_put(f, &c, 1);
    }
    const uint16_t space = ' ';
    switch (col / 2) {
    case SWKBD_KEY_SHIFT: return f->shift = !f->shift, SWKBD_CHANGED;
    case SWKBD_KEY_SPACE: return swkbd_field_put(f, &space, 1);
    case SWKBD_KEY_DELETE: return swkbd_field_delete(f);
    case SWKBD_KEY_CANCEL: return SWKBD_CANCEL;
    default: return swkbd_field_confirm(f);
    }
}
/* One step on the grid, round its edges; in the last row a step sideways is a whole key */
static inline void swkbd_field_move(SwkbdField *f, int down, int right) {
    f->row = (f->row + down + SWKBD_ROWS) % SWKBD_ROWS;
    if (right && f->row == SWKBD_ROWS - 1) f->col = (f->col / 2 * 2 + right * 2 + SWKBD_COLS) % SWKBD_COLS;
    else f->col = (f->col + right + SWKBD_COLS) % SWKBD_COLS;
}

/* The controllers' inputs at a look (raw: 1 << HOS_PAD_*, the left stick's ways among them; now in ns). confirm types the
   cell's key and back deletes (the positions bound to the Switch's A and B), L shifts and Plus is OK. An input held as
   the window opened (the A of the talk before it) counts once let go and pressed again. A move or a delete held repeats */
static inline int swkbd_field_pad(SwkbdField *f, uint64_t raw, int64_t now, int confirm, int back) {
    static const int ways[4][2] = {{HOS_PAD_UP, HOS_PAD_LS_UP}, {HOS_PAD_DOWN, HOS_PAD_LS_DOWN},
                                   {HOS_PAD_LEFT, HOS_PAD_LS_LEFT}, {HOS_PAD_RIGHT, HOS_PAD_LS_RIGHT}};
    f->armed |= ~raw;
    const uint64_t held = raw & f->armed, pressed = held & ~f->before;
    uint64_t repeats = 1ULL << back;
    for (int i = 0; i < 4; i++) repeats |= 1ULL << ways[i][0] | 1ULL << ways[i][1];
    f->before = held;
    uint64_t act = pressed;
    if (pressed & repeats) f->repeat_at = now + 350000000LL;
    else if ((held & repeats) && now >= f->repeat_at) act |= held & repeats, f->repeat_at = now + 83000000LL;
    if (!act) return SWKBD_NOTHING;
    int did = SWKBD_NOTHING;
    for (int i = 0; i < 4; i++)
        if (act >> ways[i][0] & 1 || act >> ways[i][1] & 1) {
            swkbd_field_move(f, i == 1 ? 1 : i == 0 ? -1 : 0, i == 3 ? 1 : i == 2 ? -1 : 0);
            did = SWKBD_CHANGED;
        }
    if (act >> HOS_PAD_START & 1) return swkbd_field_confirm(f);
    if (act >> back & 1) {
        const int d = swkbd_field_delete(f);
        return d == SWKBD_REFUSED && !(pressed >> back & 1) ? did : d;   /* (held on an empty text: no beep each repeat) */
    }
    if (act >> HOS_PAD_LSHOULDER & 1) return swkbd_field_press(f, SWKBD_ROWS - 1, SWKBD_KEY_SHIFT * 2);
    if (act >> confirm & 1) return swkbd_field_press(f, f->row, f->col);
    return did;
}
#endif
