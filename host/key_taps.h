/* A keyboard key pressed and let go between two of the game's input reads (host/nn_hid.c): the reads ask whether a key is
   down now, so at a low frame rate a short tap was never seen. The window notes each press with its message's time, and a
   press no read saw down is given to the reads after it, once:
   - a press at or before the last time the key was seen down is that same press (a held key's, or one whose message came
     after the read that saw it), and gives nothing;
   - a tap is down for two of the game's frames: several of the game's threads read the controller, and one that read just
     before the press takes it in the frame after. All its reads see one unbroken press;
   - a frame where the key was up comes before it, so two quick presses stay two;
   - a tap older than KEY_TAP_MAX_MS is dropped: made before a load or behind another window, it is no input any more.
   The fault and the idea of keeping a press until the next read are TotK Recomp's (runtime/input_sdl.c, ea8dfad0 and
   11b87d04; MIT, Copyright (c) 2026 Valiantsin Dzerakh), for SDL's events; written anew for Windows' key state.
   No clock and no window here: tests/test_key_taps.py. */
#pragma once
#include <stdint.h>

enum { KEY_TAP_MAX_MS = 250, KEY_TAP_FRAMES = 2 };

typedef struct {
    uint32_t pressed;    /* (the noted press's time, ms, 0 none: the window's thread writes, a read takes) */
    uint32_t seen;       /* (when a read last saw the key down, ms) */
    int was_seen;
    uint32_t since;      /* (the tap given now: when it began, ms) */
    int64_t from;        /* (and its first frame, 0 none; frames here are the game's presents + 1) */
    int64_t down_frame;  /* (the last frame a read was given the key down) */
} KeyTap;

/* The window's thread: a press (not a held key's repeats) whose message is of `ms` (GetTickCount's clock) */
static inline void key_tap_note(KeyTap *k, uint32_t ms) { __atomic_store_n(&k->pressed, ms ? ms : 1, __ATOMIC_RELEASE); }

/* A read at `now` (ms) in the game's frame `frame`: whether the key counts as down. down: it is down now; counts: the
   keyboard is the game's now (a tap noted before the menu took it is dropped) */
static inline int key_tap_read(KeyTap *k, int down, int counts, uint32_t now, int64_t frame) {
    frame++;
    if (down) {
        k->seen = now, k->was_seen = 1, k->from = 0, k->down_frame = frame;
        return 1;
    }
    if (k->from) {
        if (counts && frame - k->from < KEY_TAP_FRAMES && now - k->since <= KEY_TAP_MAX_MS) {
            k->down_frame = frame;
            return 1;
        }
        k->from = 0;
    }
    uint32_t pressed = __atomic_load_n(&k->pressed, __ATOMIC_ACQUIRE);
    if (!pressed) return 0;
    const int stale = !counts || (k->was_seen && (int32_t)(pressed - k->seen) <= 0) || now - pressed > KEY_TAP_MAX_MS;
    if (!stale && k->down_frame && frame - k->down_frame < 2) return 0;   /* (let go first, for a frame) */
    /* (a newer press noted meanwhile stays for the next read) */
    __atomic_compare_exchange_n(&k->pressed, &pressed, 0, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
    if (stale) return 0;
    k->since = now, k->from = k->down_frame = frame;
    return 1;
}
