/* (longshot, tests) The names of the input script's keys (host/nn_hid.c: KEY_<name> in HOS_INPUT_SCRIPT and
   HOS_INPUT_LIVE) as the Windows key codes the bound controls hold: KEY_A to KEY_Z and KEY_0 to KEY_9 the letters and
   digits, then the named keys below, the mouse's buttons among them (KEY_LBUTTON is the left button, which the
   controls read as a key), and KEY_#<n> any code by its number (1 to 255). Header-only, so tests/test_hid_script_keys.py
   builds it alone. */
#ifndef HOS_HID_SCRIPT_KEYS_H
#define HOS_HID_SCRIPT_KEYS_H

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* (the keys one press of the script may hold together: KEY_W+KEY_D) */
#define HID_SCRIPT_KEYS_A_PRESS 4

/* the key code of the name's first n characters (after KEY_), 0 for a name it does not know */
static inline int hid_script_key_vk(const char *name, size_t n) {
    static const struct { const char *name; int vk; } keys[] = {
        {"LBUTTON", 0x01}, {"RBUTTON", 0x02}, {"MBUTTON", 0x04}, {"XBUTTON1", 0x05}, {"XBUTTON2", 0x06},
        {"BACK", 0x08}, {"TAB", 0x09}, {"ENTER", 0x0D}, {"SHIFT", 0x10}, {"CTRL", 0x11}, {"ALT", 0x12},
        {"CAPS", 0x14}, {"ESC", 0x1B}, {"SPACE", 0x20}, {"PGUP", 0x21}, {"PGDN", 0x22}, {"END", 0x23}, {"HOME", 0x24},
        {"LEFT", 0x25}, {"UP", 0x26}, {"RIGHT", 0x27}, {"DOWN", 0x28}, {"INSERT", 0x2D}, {"DELETE", 0x2E},
        {"LSHIFT", 0xA0}, {"RSHIFT", 0xA1}, {"LCTRL", 0xA2}, {"RCTRL", 0xA3}, {"MINUS", 0xBD}, {"PLUS", 0xBB},
        {"F1", 0x70}, {"F2", 0x71}, {"F3", 0x72}, {"F4", 0x73}, {"F5", 0x74}, {"F6", 0x75}, {"F7", 0x76},
        {"F8", 0x77}, {"F9", 0x78}, {"F10", 0x79}, {"F11", 0x7A}, {"F12", 0x7B},
    };
    if (!name || !n) return 0;
    if (n == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) return name[0];
    if (name[0] == '#') {   /* KEY_#<n>: a code by its number */
        if (n < 2 || n > 4) return 0;
        int v = 0;
        for (size_t i = 1; i < n; i++) {
            if (name[i] < '0' || name[i] > '9') return 0;
            v = v * 10 + (name[i] - '0');
        }
        return v >= 1 && v <= 255 ? v : 0;
    }
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (strlen(keys[i].name) == n && !strncmp(name, keys[i].name, n)) return keys[i].vk;
    return 0;
}

#endif
