"""The device last used, which the Button prompts row's Auto follows in Tears of the Kingdom (host/prompts_used.h), no game.

Checked: an input held as the looking starts is no use, one that goes down is; a nudged mouse and a drifting or half let go
stick change nothing; two devices used in turn change the pictures no more than once in half a second, and the one used last
is shown once that is over; and that nn_hid.c gives its reads to it and prompts.c's Auto asks it.

python -I -B tests/test_prompt_used_device.py [--cc clang]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

PROGRAM = r'''
#include <stdio.h>
#include <stdlib.h>
#include "prompts_used.h"
#define MS 1000000ll
static HosUsed u;
static int64_t t;
static int look(int ms, uint64_t pad, int left, int right, uint64_t keys, uint32_t mouse) {
    const int stick[2] = {left, right};
    t += ms * MS;
    hos_used_look(&u, pad, stick, keys, mouse, t);
    return u.used;
}
static int line;
static void want(int got, int used, int at) {
    if (got != used) printf("line %d: %d, not %d\n", at, got, used), line = 1;
}
#define WANT(used, ...) want(look(__VA_ARGS__), used, __LINE__)
enum { NONE = HOS_USED_NONE, PAD = HOS_USED_PAD, KEYS = HOS_USED_KEYS };
int main(void) {
    t = 1000 * MS;
    WANT(NONE, 16, 1, 20000, 0, 1, 0);      /* held from before the first look: no use of either */
    WANT(NONE, 16, 1, 20000, 0, 1, 0);
    WANT(NONE, 16, 0, 0, 0, 0, 0);
    WANT(KEYS, 16, 0, 0, 0, 2, 0);          /* a key goes down: at once, as nothing changed before */
    WANT(KEYS, 600, 0, 9000, 0, 2, 0);      /* a drifting stick */
    WANT(KEYS, 16, 0, 16000, 0, 2, 0);
    WANT(PAD, 16, 0, 17000, 0, 2, 0);       /* past half its way */
    WANT(PAD, 100, 0, 17000, 0, 3, 0);      /* a key within the hold: waits */
    WANT(PAD, 300, 0, 17000, 0, 3, 0);
    WANT(KEYS, 100, 0, 17000, 0, 3, 0);     /* the hold is over: the one used last */
    WANT(KEYS, 600, 0, 9000, 0, 3, 0);      /* the stick still out, then again past half without having been let go */
    WANT(KEYS, 16, 0, 20000, 0, 3, 0);
    WANT(KEYS, 16, 0, 0, 0, 3, 0);
    WANT(PAD, 16, 0, 20000, 0, 3, 0);
    WANT(PAD, 100, 0, 20000, 0, 7, 0);      /* a key, then the pad again within the hold: no change after all */
    WANT(PAD, 100, 4, 20000, 0, 7, 0);
    WANT(PAD, 600, 4, 20000, 0, 7, 0);
    WANT(PAD, 600, 4, 0, 0, 7, 20);         /* the mouse nudged, again and again, but slowly */
    WANT(PAD, 300, 4, 0, 0, 7, 39);
    WANT(PAD, 300, 4, 0, 0, 7, 39);
    WANT(KEYS, 16, 4, 0, 0, 7, 1);          /* moved */
    /* a player on both at once: no more than two changes in a second */
    int changes = 0, was = u.used;
    for (int i = 0; i < 625; i++) {         /* (10 s) */
        const int now = look(16, i % 4 == 0, 0, 0, 0, i % 4 == 2 ? 50 : 0);
        changes += now != was, was = now;
    }
    if (changes < 2 || changes > 20) printf("%d changes in 10 s\n", changes), line = 1;
    return line;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='cc')
    cc = parser.parse_args().cc
    with tempfile.TemporaryDirectory(prefix='prompt-used-') as tmp:
        source, exe = Path(tmp) / 'used.c', Path(tmp) / 'used.exe'
        source.write_text(PROGRAM, encoding='utf-8')
        subprocess.run([cc, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'host'), str(source),
                        '-o', str(exe)], check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit('FAIL: ' + r.stdout)
    hid = (ROOT / 'host/nn_hid.c').read_text(encoding='utf-8')
    prompts = (ROOT / 'host/prompts.c').read_text(encoding='utf-8')
    if 'if (!hos_input_held()) hos_prompts_input(' not in hid:
        raise SystemExit('FAIL: nn_hid.c does not say what the player uses')
    if 'keys = used_device == HOS_USED_KEYS && keyboard_built;' not in prompts:
        raise SystemExit("FAIL: prompts.c's Auto does not ask the device last used")
    print('ok: the device last used')


if __name__ == '__main__':
    main()
