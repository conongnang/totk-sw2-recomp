/* nn::hid's keyboard and mouse states as the SDK lays them out (host/nn_hid.c GetKeyboardState, GetMouseStates), and
   the state of a device that is not connected. Header-only, so tests/test_hid_kbm_states.py builds it alone.

   KeyboardState, 0x30 bytes: {i64 sampling number; u32 modifiers; u32 attributes (bit 0 connected); u8 keys[32], a bit
   a USB HID usage}.
   MouseState, 0x28 bytes: {i64 sampling number; i32 x, y, delta x, delta y, wheel delta x, wheel delta y; u32 buttons;
   u32 attributes (bit 0 transferable, bit 1 connected)}. */
#ifndef HOS_HID_KBM_STATES_H
#define HOS_HID_KBM_STATES_H

#include <stdint.h>
#include <string.h>

#define HID_KEYBOARD_STATE_SIZE 0x30
#define HID_MOUSE_STATE_SIZE 0x28
#define HID_KEYBOARD_ATTR_CONNECTED 1u
#define HID_MOUSE_ATTR_CONNECTED 2u

/* a keyboard that is not there: no key, no modifier, attributes 0 */
static inline void hid_keyboard_state_none(void *out, int64_t sampling) {
    uint8_t *p = (uint8_t *)out;
    memset(p, 0, HID_KEYBOARD_STATE_SIZE);
    memcpy(p, &sampling, 8);
}

/* a mouse that is not there: no motion, no button, attributes 0 */
static inline void hid_mouse_state_none(void *out, int64_t sampling) {
    uint8_t *p = (uint8_t *)out;
    memset(p, 0, HID_MOUSE_STATE_SIZE);
    memcpy(p, &sampling, 8);
}

#endif
