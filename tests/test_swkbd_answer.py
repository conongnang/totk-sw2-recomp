"""Check the software keyboard's answer (host/swkbd_answer.h, used by host/nn_swkbd.c's ShowKeyboard) on synthetic
ShowKeyboardArgs; no game.

The cases: TotK's horse-naming config (UserName, at most 9 units, '@' '%' '\\' disabled, UTF-16, no initial text) gets
the default name; the game's initial text wins over it; HOS_SWKBD_ANSWER wins over both, has its disabled keys dropped
and is cut to the length asked; "<cancel>" cancels; a minimum length the answer does not reach cancels; a numeric pad
gets digits and no surrogate pair; half a pair alone is dropped; the String is always terminated and a surrogate pair is
never split, in both encodings.

python -I -B tests/test_swkbd_answer.py [--cc clang]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]

TEST = r'''
#include "swkbd_answer.h"
#include <stdio.h>
#include <stdlib.h>
static int failed;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed = 1; } } while (0)
static void put32(uint8_t *a, int off, uint32_t v) { memcpy(a + off, &v, 4); }
static void horse(uint8_t *a) {   /* TotK's config at the stable */
    memset(a, 0, SWKBD_ARG_SIZE);
    put32(a, SWKBD_MAX_LEN, 9);
    put32(a, SWKBD_DISABLED, 1u << 2 | 1u << 3 | 1u << 5);
}
static int utf8_is(const SwkbdAnswer *s, const char *want) {
    char b[SWKBD_MAX_UNITS * 3 + 1];
    swkbd_utf16_to_utf8(s->text, s->len, b, sizeof b);
    return !strcmp(b, want);
}
int main(void) {
    static uint8_t a[SWKBD_ARG_SIZE];
    SwkbdAnswer s;
    horse(a);
    swkbd_answer(a, NULL, 0, NULL, &s);
    CHECK(s.confirmed && utf8_is(&s, SWKBD_DEFAULT_NAME) && s.max_len == 9);
    const uint16_t init[] = {'R', 'o', 'a', 'c', 'h', 0};
    swkbd_answer(a, init, 6, NULL, &s);
    CHECK(s.confirmed && utf8_is(&s, "Roach"));
    swkbd_answer(a, init, 6, "", &s);   /* (an empty switch is unset) */
    CHECK(s.confirmed && utf8_is(&s, "Roach"));
    swkbd_answer(a, init, 6, "Ep@on%a\\ the Second", &s);
    CHECK(s.confirmed && utf8_is(&s, "Epona the") && s.len == 9);
    swkbd_answer(a, init, 6, "<cancel>", &s);
    CHECK(!s.confirmed && s.len == 0);
    put32(a, SWKBD_MIN_LEN, 6);
    swkbd_answer(a, NULL, 0, "Abc", &s);
    CHECK(!s.confirmed);
    horse(a);
    put32(a, SWKBD_TYPE, SWKBD_TYPE_NUMPAD);
    swkbd_answer(a, NULL, 0, NULL, &s);
    CHECK(s.confirmed && utf8_is(&s, "0"));
    swkbd_answer(a, NULL, 0, "a1b2", &s);
    CHECK(s.confirmed && utf8_is(&s, "12"));
    /* surrogates: a half alone is dropped, a pair that just fits is kept, a number pad takes no pair and goes on after it */
    horse(a);
    put32(a, SWKBD_MAX_LEN, 3);
    const uint16_t lone[] = {0xd83d, 'A', 0xdc34, 'B', 0xd83d, 0};
    swkbd_answer(a, lone, 5, NULL, &s);
    CHECK(s.confirmed && s.len == 2 && utf8_is(&s, "AB"));
    swkbd_answer(a, NULL, 0, "A\xf0\x9f\x90\xb4", &s);
    CHECK(s.len == 3 && utf8_is(&s, "A\xf0\x9f\x90\xb4"));
    swkbd_answer(a, NULL, 0, "AB\xf0\x9f\x90\xb4", &s);
    CHECK(s.len == 2 && utf8_is(&s, "AB"));
    put32(a, SWKBD_TYPE, SWKBD_TYPE_NUMPAD);
    swkbd_answer(a, NULL, 0, "1\xf0\x9f\x90\xb4" "23", &s);
    CHECK(s.len == 3 && utf8_is(&s, "123"));
    /* the String: UTF-16 cut before a pair it cannot hold whole, terminated */
    horse(a);
    swkbd_answer(a, NULL, 0, "Ab\xf0\x9f\x90\xb4", &s);   /* (A, b, a horse face: a surrogate pair) */
    CHECK(s.len == 4);
    uint8_t out[SWKBD_OUT_MAX];
    memset(out, 0xee, sizeof out);
    size_t n = swkbd_encode(&s, 0, out, 8);   /* (room for 3 units and the terminator) */
    CHECK(n == 6 && out[0] == 'A' && out[2] == 'b' && out[4] == 0 && out[5] == 0 && out[6] == 0xee);
    n = swkbd_encode(&s, 0, out, sizeof out);
    CHECK(n == 10 && out[8] == 0 && out[9] == 0);
    memset(out, 0xee, sizeof out);
    n = swkbd_encode(&s, 1, out, 5);   /* (UTF-8: the 4-byte character does not fit after "Ab") */
    CHECK(n == 3 && !strcmp((char *)out, "Ab"));
    n = swkbd_encode(&s, 1, out, sizeof out);
    CHECK(n == 7 && !strcmp((char *)out, "Ab\xf0\x9f\x90\xb4"));
    CHECK(swkbd_encode(&s, 0, out, 1) == 0 && swkbd_encode(&s, 1, out, 0) == 0);
    if (!failed) printf("swkbd answer: all cases right\n");
    return failed;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='cc')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='swkbd-answer-') as tmp:
        directory = Path(tmp)
        (directory / 'swkbd_test.c').write_text(TEST, encoding='utf-8')
        exe = directory / 'swkbd_test.exe'
        subprocess.run([args.cc, '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'host'),
                        str(directory / 'swkbd_test.c'), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
