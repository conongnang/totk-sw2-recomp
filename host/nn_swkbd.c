/* nn::swkbd::ShowKeyboard: the software keyboard, answered by the host.

   On the console the call starts the keyboard library applet, which takes the screen until the player confirms or
   cancels; the SDK's ShowKeyboard reaches the applet over IPC, so the builder makes it a host function. As a stub
   (the builder's "unimplemented import") it returned 0 with nothing written: the game read whatever its string buffer
   held as the player's text. TotK calls it in one place, naming a horse at a stable (TotK Recomp `runtime/swkbd.c`:
   the UserName preset, at most 9 characters, '@' '%' '\' disabled, UTF-16 out, no initial text; an empty answer
   counts as not named).

   The answer: HOS_SWKBD_ANSWER when set (its text; "<cancel>" cancels), with no window. Else the player's, typed in a
   window over the game's that starts with the game's initial text (host/swkbd_window.c); the call waits for it, as the
   console's does. Where there is no window to ask in, the game's initial text, else a default name, confirmed at once.

   The ShowKeyboardArg is the KeyboardConfig, then the work buffer's {pointer, size}. Offsets from TotK Recomp's
   (adapted there from MacNativeGames' swkbd_host.c, MIT) for SDK 20.5, checked against TotK's Switch 2 sdk module
   (6fc84352): MakePreset clears 0x518 bytes of config, SetInitialText (sdk 0x842df280) writes the length at +0x3c4,
   the offset at +0x3c0 and copies the text to [+0x518] + offset. The pure SDK helpers around it (MakePreset,
   GetRequiredWorkBufferSize, GetRequiredStringBufferSize) stay lifted (build-driver hle.rs KEEP_LIFTED). */
#include "hos.h"
#include <stdlib.h>
#include <string.h>
#include "swkbd_answer.h"
#include "swkbd_window.h"
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* Result ShowKeyboard(String *out, const ShowKeyboardArg &arg); String = {pointer, byte size} */
HLE(_ZN2nn5swkbd12ShowKeyboardEPNS0_6StringERKNS0_15ShowKeyboardArgE) {
    const uint64_t str = ARG(0), arg = ARG(1);
    const uint8_t *a = hos_guest_range(arg, SWKBD_ARG_SIZE);
    const uint64_t *s = hos_guest_range(str, 16);
    if (!a || !s) {
        hos_log("swkbd: ShowKeyboard with a bad argument (string %#llx, arg %#llx): cancelled", (unsigned long long)str,
                (unsigned long long)arg);
        RET(SWKBD_RESULT_CANCELED);
        return;
    }
    /* (the initial text, when the game set one and it lies in its work buffer) */
    uint64_t work, work_size;
    memcpy(&work, a + SWKBD_ARG_WORK, 8);
    memcpy(&work_size, a + SWKBD_ARG_WORK + 8, 8);
    int32_t init_off, init_len;
    memcpy(&init_off, a + SWKBD_INIT_OFF, 4);
    memcpy(&init_len, a + SWKBD_INIT_LEN, 4);
    const uint16_t *initial = NULL;
    if (init_len > 0 && init_off >= 0 && work && (uint64_t)init_off + (uint64_t)init_len * 2 <= work_size)
        initial = hos_guest_range(work + (uint64_t)init_off, (uint64_t)init_len * 2);
    SwkbdAnswer ans;
    const char *forced = getenv("HOS_SWKBD_ANSWER");
    swkbd_answer(a, initial, initial ? (size_t)init_len : 0, forced, &ans);
    if (!(forced && *forced)) {
        SwkbdAnswer typed = ans;
        if (!initial || !init_len) typed.len = 0, typed.text[0] = 0;   /* (the field starts empty, not with the default name) */
        if (hos_swkbd_window(&typed)) ans = typed;
    }
    const uint64_t buf = s[0], size = s[1];
    uint8_t out[SWKBD_OUT_MAX];
    const size_t n = ans.confirmed ? swkbd_encode(&ans, a[SWKBD_UTF8] != 0, out, size < sizeof out ? (size_t)size : sizeof out) : 0;
    if (n && hos_guest_range(buf, n)) hos_guest_copy(buf, out, n);
    char shown[SWKBD_MAX_UNITS * 3 + 1];
    swkbd_utf16_to_utf8(ans.text, ans.len, shown, sizeof shown);
    hos_log("swkbd: ShowKeyboard (lr %#llx; %d-%d units, disabled keys %#x, %s out): %s%s%s (%s)",
            (unsigned long long)c->x[30], ans.min_len, ans.max_len, ans.disabled, a[SWKBD_UTF8] ? "UTF-8" : "UTF-16",
            ans.confirmed ? "\"" : "cancelled", ans.confirmed ? shown : "", ans.confirmed ? "\"" : "", ans.from);
    RET(ans.confirmed ? 0 : SWKBD_RESULT_CANCELED);
}
