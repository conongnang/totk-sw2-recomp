/* (totk) The device last used, for the Button prompts row's Auto: a controller's icons once a controller is used, the keyboard's
   once a key or the mouse is. No more than one change in half a second, a nudged mouse or a drifting stick is no use of
   either, and an input held as the looking starts (or across a change of device) is not one: it counts as it goes down.
   The rule and its numbers are TotK Recomp's runtime/prompts_switch.h (github.com/valentderah/totk-pc-recomp 12eac022; MIT,
   Copyright (c) 2026 Valiantsin Dzerakh; there after IamSwan's pull request #1716 and Weeping of the Empire, MIT).
   No host in it: tests/test_prompt_used_device.py compiles it alone. */
#pragma once
#include <stdint.h>

enum { HOS_USED_NONE, HOS_USED_PAD, HOS_USED_KEYS };   /* (none: nothing used since the start) */
#define HOS_USED_HOLD_NS 500000000ll           /* the least time between two changes */
#define HOS_USED_MOUSE_COUNTS 40               /* the mouse counts once it moved so much ... */
#define HOS_USED_MOUSE_NS 250000000ll          /* ... within so long */
#define HOS_USED_STICK_ON 16384                /* a stick counts past half its way (0..32767), */
#define HOS_USED_STICK_OFF 8192                /* and again once it was back under a quarter */

typedef struct {
    int used;              /* HOS_USED_*, what is shown */
    int want;              /* the one waiting for the hold to end, 0 none */
    int64_t changed;       /* when `used` last changed, 0 not yet */
    uint64_t pad, keys;    /* what was held at the last look */
    int looked, stick[2];  /* (a look was made; each stick past half its way since it was last let go) */
    int64_t mouse_since;
    uint32_t mouse;
} HosUsed;

static inline void hos_used_by(HosUsed *u, int device) { u->want = device == u->used ? 0 : device; }

/* one read of the devices: the controllers' inputs held and their sticks' largest axes (0..32767), the keys and mouse buttons
   held (a bit each, whichever), how far the mouse moved since the read before, now in ns; 1 when `used` changed */
static inline int hos_used_look(HosUsed *u, uint64_t pad, const int stick[2], uint64_t keys, uint32_t mouse, int64_t now) {
    int pad_used = (pad & ~u->pad) != 0;
    const int keys_used = (keys & ~u->keys) != 0;
    for (int i = 0; i < 2; i++) {
        if (stick[i] > HOS_USED_STICK_ON && !u->stick[i]) pad_used = 1, u->stick[i] = 1;
        else if (stick[i] < HOS_USED_STICK_OFF) u->stick[i] = 0;
    }
    u->pad = pad, u->keys = keys;
    if (u->looked) {   /* (the first look's inputs were held before it) */
        if (pad_used) hos_used_by(u, HOS_USED_PAD);
        if (keys_used) hos_used_by(u, HOS_USED_KEYS);
        if (mouse) {
            if (!u->mouse || now - u->mouse_since > HOS_USED_MOUSE_NS) u->mouse = 0, u->mouse_since = now;
            u->mouse += mouse;
            if (u->mouse >= HOS_USED_MOUSE_COUNTS) u->mouse = 0, hos_used_by(u, HOS_USED_KEYS);
        }
    }
    u->looked = 1;
    if (!u->want || (u->changed && now - u->changed < HOS_USED_HOLD_NS)) return 0;
    u->used = u->want, u->want = 0, u->changed = now;
    return 1;
}
