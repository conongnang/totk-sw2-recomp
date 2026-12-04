"""Game-free: the input script's keyboard and mouse, and the game's own keyboard and mouse states (host/nn_hid.c).

1. host/hid_script_keys.h: the names of KEY_<name> in HOS_INPUT_SCRIPT and HOS_INPUT_LIVE are the Windows key codes
   the bound controls hold (the letters and digits, the named keys, the mouse's buttons, KEY_#<n>), and a name it does
   not know is 0.
2. host/hid_kbm_states.h: the keyboard and mouse states nn::hid::GetKeyboardState and GetMouseStates hand the game are
   the SDK's sizes (0x30, 0x28), written whole, with the sampling number first and no device connected (TotK's Switch 2
   Edition imports both; they were stubs, which wrote nothing).
3. host/nn_hid.c holds the script's keys and mouse to the real devices' path: key() reads the script's keys and never
   GetAsyncKeyState while the script has the keyboard (a test run must not take the keys typed in another window),
   read_input reads no player's controller then and counts the window as in front, mouse_stick takes the script's
   motion as a captured mouse's, and parse_presses turns the mode on at a KEY_.

python -I -B tests/test_hid_script_input.py [--cc gcc]
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cc", "gcc"]

ROOT = Path(__file__).resolve().parents[1]
KEYS_H = ROOT / "host" / "hid_script_keys.h"
KBM_H = ROOT / "host" / "hid_kbm_states.h"

# (name after KEY_, the Windows key code; 0: no such key)
KEYS = [
    ("W", 0x57), ("A", 0x41), ("Z", 0x5A), ("0", 0x30), ("9", 0x39), ("SPACE", 0x20), ("SHIFT", 0x10),
    ("CTRL", 0x11), ("TAB", 0x09), ("CAPS", 0x14), ("UP", 0x26), ("DOWN", 0x28), ("LEFT", 0x25), ("RIGHT", 0x27),
    ("LBUTTON", 0x01), ("RBUTTON", 0x02), ("MBUTTON", 0x04), ("XBUTTON1", 0x05), ("F1", 0x70), ("F12", 0x7B),
    ("MINUS", 0xBD), ("PLUS", 0xBB), ("#65", 65), ("#255", 255), ("#1", 1),
    ("#0", 0), ("#256", 0), ("#", 0), ("#6a", 0), ("w", 0), ("SPAC", 0), ("SPACEX", 0), ("", 0), ("AB", 0),
]


def function(text, start):
    i = text.index(start + " {")   # (the definition, not a declaration)
    end, depth = text.index("{", i) + 1, 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[i:end]


def check_wiring(src):
    key = function(src, "static int key(int vk)")
    if "script_devices ? script_key_down(vk) : (GetAsyncKeyState(vk) & 0x8000) != 0" not in key:
        sys.exit("FAIL: key() reads the real keyboard while the input script has it (or not the script's keys)")
    read = function(src, "static void read_input(uint64_t *buttons, uint64_t *taps, int32_t stick[4])")
    if "input_in_front = script_devices ? 1 : game_in_front();" not in read:
        sys.exit("FAIL: read_input does not count the window as in front for the script's keyboard and mouse")
    if "if (!script_devices) pads_read(&pb, ps, &deck_builtin_input);" not in read:
        sys.exit("FAIL: read_input reads the player's controllers while the input script has the devices")
    stick = function(src, "static int mouse_stick(int32_t *rx, int32_t *ry, int pointing)")
    m = re.search(r"else if \(script_devices\) \{(.*?)\}", stick, re.S)
    if not m or "captured = 1" not in m.group(1) or "hos_script_mouse_take(&dx, &dy)" not in m.group(1):
        sys.exit("FAIL: mouse_stick does not take the script's motion as a captured mouse's")
    parse = function(src, "static int parse_presses(const char *s, int64_t base_ms, int live)")
    if "hid_script_key_vk(s + 4, n - 4)" not in parse or "script_devices_on(" not in parse:
        sys.exit("FAIL: parse_presses does not read KEY_<name> or does not give the script the devices")
    for sym in ("_ZN2nn3hid16GetKeyboardStateEPNS0_13KeyboardStateE", "_ZN2nn3hid14GetMouseStatesEPNS0_10MouseStateEi"):
        if "HLE(" + sym + ")" not in src:
            sys.exit("FAIL: host/nn_hid.c has no HLE for " + sym)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", default="cc")
    args = ap.parse_args()
    check_wiring((ROOT / "host" / "nn_hid.c").read_text(encoding="utf-8"))

    table = ",\n".join('    {"%s", %d}' % (n, v) for n, v in KEYS)
    fixture = f"""#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "{KEYS_H.as_posix()}"
#include "{KBM_H.as_posix()}"
int main(void) {{
    static const struct {{ const char *name; int vk; }} keys[] = {{
{table}
    }};
    int bad = 0;
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++) {{
        /* (the name is cut from a longer script, as parse_presses gives it: its length, not its end) */
        char line[64];
        snprintf(line, sizeof line, "%s+KEY_D/300,", keys[i].name);
        const int got = hid_script_key_vk(line, strlen(keys[i].name));
        if (got != keys[i].vk) fprintf(stderr, "FAIL: KEY_%s is %d, not %d\\n", keys[i].name, got, keys[i].vk), bad = 1;
    }}
    if (hid_script_key_vk(NULL, 3)) fprintf(stderr, "FAIL: no name is a key\\n"), bad = 1;
    uint8_t kb[HID_KEYBOARD_STATE_SIZE + 8], ms[HID_MOUSE_STATE_SIZE + 8];
    memset(kb, 0xAB, sizeof kb), memset(ms, 0xAB, sizeof ms);
    hid_keyboard_state_none(kb, 0x0102030405060708LL);
    hid_mouse_state_none(ms, 42);
    int64_t s;
    memcpy(&s, kb, 8);
    if (s != 0x0102030405060708LL) fprintf(stderr, "FAIL: the keyboard's sampling number\\n"), bad = 1;
    memcpy(&s, ms, 8);
    if (s != 42) fprintf(stderr, "FAIL: the mouse's sampling number\\n"), bad = 1;
    for (int i = 8; i < HID_KEYBOARD_STATE_SIZE; i++) if (kb[i]) fprintf(stderr, "FAIL: keyboard byte %d\\n", i), bad = 1;
    for (int i = 8; i < HID_MOUSE_STATE_SIZE; i++) if (ms[i]) fprintf(stderr, "FAIL: mouse byte %d\\n", i), bad = 1;
    for (int i = 0; i < 8; i++)
        if (kb[HID_KEYBOARD_STATE_SIZE + i] != 0xAB || ms[HID_MOUSE_STATE_SIZE + i] != 0xAB)
            fprintf(stderr, "FAIL: written past a state\\n"), bad = 1;
    if (HID_KEYBOARD_STATE_SIZE != 0x30 || HID_MOUSE_STATE_SIZE != 0x28) fprintf(stderr, "FAIL: the SDK's sizes\\n"), bad = 1;
    return bad;
}}
"""
    with tempfile.TemporaryDirectory() as tmp:
        c, exe = Path(tmp) / "t.c", Path(tmp) / "t"
        c.write_text(fixture)
        r = subprocess.run([args.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit("FAIL: compile\n" + r.stderr)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr.strip())
    print(f"ok: the input script's keys ({len(KEYS)} names), the keyboard and mouse states, and the script's devices "
          "held to the real devices' path")


if __name__ == "__main__":
    main()
