"""Tears of the Kingdom's button prompts (host/prompts_totk.c), over a made-up game: no game file.

The build's list (totk.bin), a layout archive, a message archive, two font archives and a size table are made here, small and
of the same shapes. Checked: what each face and each set of controls puts where; that nothing is served for the Switch's face
on the default controls; that the font archive names its new font, its old bytes kept, and the size table grows by as much, or
the archive is not served; that a mod's file which is none of the game's is left alone and its size table gets the entries; that a mod's font archive with the
game's button font, and its message archive with the game's letters at other places, get the prompts too; that a place which holds
anything else than the build read is left alone; that a file is made once per face and controls; and that a damaged totk.bin
serves nothing.

And the prompts changed while the game runs (host/totk_prompts_live.c; HOS_TOTK_PROMPTS_LIVE=0 in all the above): the files
served then, the codes the game's font is asked for, its glyphs asked anew twice, the images written over the archive's own
alone, and the panes of the diamond moved to the sides of the new controls, but for a value an animation has set.

python -I -B tests/test_totk_prompts.py [--cc clang]
"""
import argparse
import itertools
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]
FACES, PADS = 6, 17
NONE = 0xFFFF
SWITCH = [1, 0, 3, 2, 7, 8, 9, 10, 15, 16, 6, 4, 13, 11, 14, 12]
LABELS = [0, 1, 2, 3] + SWITCH[4:]   # (A at the bottom, B right, X left, Y top)
SWAP_AB = [0, 1, 3, 2] + SWITCH[4:]   # (A at the bottom, B right, X top, Y left: the Swap A/B layout)
SWAP_XY = [1, 0, 2, 3] + SWITCH[4:]
GAMECUBE = [0, 2, 1, 3] + SWITCH[4:]   # (A at the bottom, B left, X right, Y top)
STICK_X = [0, 1, 7, 2] + SWITCH[4:]   # (X on the left stick's click: the side left over, the top)
SIDE = {1: 0, 0: 1, 3: 2, 2: 3}   # (a pad input's side of the diamond: right, bottom, top, left)
KEYS = [ord('E'), ord('Q'), ord('R'), ord('F')] + [0] * 12
WASD = [ord(c) for c in 'WSAD']
COMMON = 'UI/LayoutArchive/Common.Product.140.Nin_Ounce_NVN2.blarc.zs'
WORDS = 'Mals/USen.Product.142.sarc.zs'
FONTS = ['Font/Font.Nin_Ounce_NVN2.bfarc.zs', 'Font/Font_KRko.Nin_Ounce_NVN2.bfarc.zs']
TABLE = 'System/Resource/ResourceSizeTable.Product.143.Nin_Ounce_NVN2.rsizetable.zs'
PICTURE = 64
LAYOUT = 400   # (the action prompt's place in the Common archive)
LETTER = 0xA760   # (host/prompts_totk.h HOS_TOTK_LETTER_CODE)
OWN = bytes([201, 202, 203, 204])   # (the byte of the diamond each of A, B, X and Y has on its Switch side)


def check(cond, what):
    if not cond:
        raise SystemExit('FAIL: ' + what)


def diamond(*sides):
    """The diamond's bytes with A, B, X and Y on these sides."""
    return bytes(OWN[b] if s == b else 10 * b + s for b, s in enumerate(sides))


def fnv(b):
    h = 0xCBF29CE484222325
    for c in b:
        h = (h ^ c) * 0x100000001B3 & (1 << 64) - 1
    return h


def name(s):
    b = s.encode()
    return struct.pack('<I', len(b)) + b + bytes(-len(b) % 4)


def font_archive(font, more):
    """a SARC's header and table with one file, the font, then `more` bytes no one names; and the font's node and place"""
    data = 0x40
    b = struct.pack('<4sHHIIHH', b'SARC', 0x14, 0xFEFF, data + len(font) + more, data, 0x100, 0)
    b += struct.pack('<4sHHI', b'SFAT', 12, 1, 0x65)
    node = len(b)
    b += struct.pack('<IIII', 1, 0x1000000, 0, len(font))
    return b.ljust(data, b'\0') + font + bytes(range(more)), node, data


def msbt(texts):
    """a message file of these labels and UTF-16 texts, and each text's place in it"""
    lbl = struct.pack('<III', 1, len(texts), 12) + b''.join(bytes([len(k)]) + k.encode() + struct.pack('<I', i) for i, k in enumerate(texts))
    at, body, starts = 4 + 4 * len(texts), b'', []
    for t in texts.values():
        starts.append(at + len(body))
        body += t.encode('utf-16-le') + b'\0\0'
    txt = struct.pack(f'<{1 + len(texts)}I', len(texts), *starts) + body
    out = b'MsgStdBn' + struct.pack('<HHBBHHI10x', 0xFEFF, 0, 1, 3, 2, 0, 0)
    places = {}
    for magic, part in ((b'LBL1', lbl), (b'TXT2', txt)):
        if magic == b'TXT2':
            places = {k: len(out) + 16 + s for k, s in zip(texts, starts)}
        out += struct.pack('<4sI8x', magic, len(part)) + part
        out += b'\xab' * (-len(out) % 16)
    return out, places


def sarc(files):
    """a SARC of these files, and each file's place in it"""
    names, nodes, at, body, places = b'', b'', 0, b'', {}
    for n, b in files.items():
        nodes += struct.pack('<IIII', 0, 0x1000000 | len(names) // 4, len(body), len(body) + len(b))
        names += n.encode().ljust(len(n) // 4 * 4 + 4, b'\0')
        places[n] = len(body)
        body += b.ljust((len(b) + 15) // 16 * 16, b'\0')
    data = (0x20 + len(nodes) + 8 + len(names) + 15) // 16 * 16
    head = struct.pack('<4sHHIIHH', b'SARC', 0x14, 0xFEFF, data + len(body), data, 0x100, 0)
    head += struct.pack('<4sHHI', b'SFAT', 12, len(files), 0x65) + nodes + struct.pack('<4sHH', b'SFNT', 8, 0) + names
    return head.ljust(data, b'\0') + body, {n: data + p for n, p in places.items()}


def action_prompt():
    """a layout of three panes a button (a plain one, a text, a base image), what the build lists of them, and the bytes that put each
    button on another side"""
    lay, panes, moves = bytearray(b'FLYT'.ljust(0x20, b'\0')), [], []
    for b in range(4):
        for kind in range(3):
            who = (b'N_Btn%c_00', b'T_Guide%c_00', b'P_Base%c_00')[kind] % b'ABXY'[b:b + 1]
            at = len(lay)
            sides = [struct.pack('<8f', *(10 * kind + s + i / 8 for i in range(8))) + bytes([s, 4 + s if kind == 1 else 0, 0, 0]) for s in range(4)]
            sections = []
            for side in sides:
                section = bytearray(0x60)
                section[9], section[12:36], section[0x2C:0x4C], section[0x5C] = side[32], who.ljust(24, b'\0'), side[:32], side[33]
                sections.append(section)
            lay += sections[b]
            moves += [(LAYOUT + at + i, was, new, b, s) for s in range(4) for i, (was, new) in enumerate(zip(sections[b], sections[s])) if was != new]
            panes.append(who.ljust(24, b'\0') + struct.pack('<IBBH', LAYOUT + at, b, kind, 0) + b''.join(sides))
    lay[12:16] = struct.pack('<I', len(lay))
    return bytes(lay), panes, moves


def restbl(entries):
    hashed = sorted((zlib.crc32(k[:-3].encode()), v) for k, v in entries.items())
    return struct.pack('<6sIIII', b'RESTBL', 1, 160, len(hashed), 0) + b''.join(struct.pack('<II', *e) for e in hashed)


def table_of(b):
    n = struct.unpack_from('<I', b, 14)[0]
    return dict(struct.unpack_from('<II', b, 22 + 8 * i) for i in range(n))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='cc')
    cc = parser.parse_args().cc
    with tempfile.TemporaryDirectory(prefix='totk-prompts-') as tmp:
        d = Path(tmp)
        for sub in ('prompts', 'made', 'UI/LayoutArchive', 'Mals', 'Font', 'System/Resource'):
            (d / sub).mkdir(parents=True)
        # the layout archive: two images (A's, the left stick's), a letter B, a byte of the diamond for each button
        common = bytearray(b'.' * 400)
        common[100:100 + PICTURE] = b'A' * PICTURE
        common[200:200 + PICTURE] = b'S' * PICTURE
        common[300:302] = b'B\0'
        common[310:314] = OWN
        layout_bytes, panes, moves = action_prompt()
        common += layout_bytes
        common[:12] = struct.pack('<4sII', b'SARC', 0, len(common))
        words = bytearray(b'-' * 40)
        words[10:14] = b'A\0Y\0'
        fonts = [font_archive(b'old font' * 3, m) for m in (0, 50)]
        (d / COMMON).write_bytes(common)
        (d / WORDS).write_bytes(words)
        for rel, f in zip(FONTS, fonts):
            (d / rel).write_bytes(f[0])
        game_table = restbl({FONTS[0]: 1000, FONTS[1]: 2000, 'Other/File.zs': 5})
        (d / TABLE).write_bytes(game_table)
        new_font = b'HEAD----' + bytes(range(200))
        (d / 'prompts/External.bfotf').write_bytes(new_font)
        # the list: picture i is bytes of i; a pad input's picture and letter are face * 17 + input; a key's its code
        pads = [f * PADS + i for f in range(FACES) for i in range(PADS)]
        keys = [c if c in KEYS + WASD else NONE for c in range(256)]
        pictures = 121
        plan = b''.join(struct.pack(f'<{len(t)}H', *t) for t in (pads, [0x4000 + p for p in pads], keys, keys, [120, 0]))
        plan += name(COMMON) + struct.pack('<II', len(common), 2)
        for at, shows in ((100, 0), (200, 0x101)):
            plan += struct.pack('<IIQ', at, shows, fnv(common[at:at + PICTURE]))
        plan += struct.pack('<III', 1, 300, 1) + struct.pack('<I', 12 + len(moves))
        plan += b''.join(struct.pack('<IBBBB', 310 + b, OWN[b], 10 * b + s, b, s) for b in range(4) for s in range(4) if s != b)
        plan += b''.join(struct.pack('<IBBBB', *m) for m in moves)
        plan += struct.pack('<I', 1) + name(WORDS) + struct.pack('<IIIIII', len(words), 2, 10, 0, 12, 3)
        plan += struct.pack('<I', 2)
        for rel, (b, node, at) in zip(FONTS, fonts):
            plan += name(rel) + struct.pack('<IIIIQ', len(b), node, at, 24, fnv(b[at:at + 24]))
        # what the live part follows: the images' own pictures, the layout (made below) and two panes a button, at place 400 on
        plan += struct.pack('<II', 121, 122) + struct.pack('<III', LAYOUT, len(layout_bytes), len(panes)) + b''.join(panes)
        pictures = 123
        plan += struct.pack('<II', pictures, PICTURE) + b''.join(bytes([i]) * PICTURE for i in range(121)) + b'A' * PICTURE + b'S' * PICTURE
        plan = struct.pack('<4sIIII', b'HPTK', 4, 20 + len(plan), FACES, PADS) + plan
        (d / 'prompts/totk.bin').write_bytes(plan)

        exe = d / 'totk_prompts.exe'
        posix = [] if 'mingw' in cc or subprocess.run([cc, '-dumpmachine'], capture_output=True, text=True).stdout.find('mingw') >= 0 \
            or subprocess.run([cc, '-dumpmachine'], capture_output=True, text=True).stdout.find('windows') >= 0 \
            else ['-I' + str(ROOT / 'host/posix'), str(ROOT / 'host/posix/win32_posix.c'), '-lpthread',
                  # (gcc's alone, of win32_posix.c, which the game builds with clang: names it cuts on purpose, and a
                  # variable no path changes between getcontext's two returns)
                  '-Wno-unknown-warning-option', '-Wno-format-truncation', '-Wno-clobbered']
        subprocess.run([cc, '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-include', 'stdarg.h',
                        '-I' + str(ROOT / 'host'), str(ROOT / 'tests/totk_prompts_test.c'), str(ROOT / 'host/restbl.c'),
                        '-o', str(exe), *posix], check=True)

        def run(face, binds, *asks, keys_=KEYS, move=WASD, fresh=True, live='0'):
            if fresh:
                for f in (d / 'made').iterdir():
                    f.unlink()
            numbers = ','.join(map(str, [*binds, *keys_, *move]))
            r = subprocess.run([str(exe), str(d), str(face), numbers, *asks], capture_output=True, text=True, check=True,
                               env={**os.environ, 'HOS_TOTK_PROMPTS_LIVE': live})
            run.log = r.stderr
            return r.stdout.split('\n')[:-1]

        def bytes_of(path):
            check(path != '-', 'a file is served')
            return Path(path).read_bytes()

        every = [TABLE.lower(), *(f.lower() for f in FONTS), WORDS.lower(), 'common:' + COMMON]
        check(run(0, SWITCH, *every) == ['-'] * 5, "the Switch's face on the default controls: the game's own files")

        # Xbox's, A at the bottom
        table, font0, font1, text, layout = run(1, LABELS, *every)
        t = table_of(bytes_of(table))
        want = [((len(f[0]) + 255) // 256 * 256 + len(new_font) - len(f[0]) + 31) // 32 * 32 for f in fonts]
        check([t[zlib.crc32(f[:-3].encode())] for f in FONTS] == [1000 + want[0], 2000 + want[1]], 'the entries grow as the archives')
        check(t[zlib.crc32(b'Other/File')] == 5, 'no other entry changes')
        for path, (old, node, at) in zip((font0, font1), fonts):
            b = bytes_of(path)
            start, end = struct.unpack_from('<II', b, node + 8)
            place = (len(old) + 255) // 256 * 256
            check((start + 0x40, end + 0x40) == (place, len(b)) and struct.unpack_from('<I', b, 8)[0] == len(b), 'the font at the end')
            check(b[at:len(old)] == old[at:], 'the rest of the archive is as it was')
            key = struct.pack('<I', 0x01020304)
            plain = bytes(c ^ key[i % 4] for i, c in enumerate(b[place + 8:]))
            check(plain[:2] == bytes([1, 0]) and plain[2:] == new_font[10:], 'the bound font, encrypted')
        w = bytes_of(text)
        check(struct.unpack_from('<HH', w, 10) == (0x4000 + 17, 0x4000 + 17 + 3) and len(w) == len(words), "the texts' letters")
        c = bytes_of(layout)
        check(c[100:164] == bytes([17]) * 64 and c[200:264] == b'S' * 64, "A's image, and the stick's as it was")
        check(struct.unpack_from('<H', c, 300)[0] == 0x4000 + 18 and c[310:314] == diamond(1, 0, 3, 2), 'the letter and the diamond')
        check(sum(a != b for a, b in zip(c[:LAYOUT], common)) == 64 + 2 + 4, 'nothing else changes')
        run(1, LABELS, *every, fresh=False)
        check(run.log.count('as made before') == 4, 'made once: ' + run.log)
        run(2, LABELS, *every, fresh=False)
        check('as made before' not in run.log, 'made again for another face')

        # PS4's on the Switch's places: the diamond stays
        c = bytes_of(run(2, SWITCH, 'common:' + COMMON)[0])
        check(c[100] == 2 * 17 + 1 and c[310:314] == OWN, "an image by its input, the Switch's diamond")
        # each button on the side its controls have it on, in any order (issue 19: with A and B alone swapped, Cross stayed on the
        # right and Circle at the bottom); one that is on no face button has the side left over
        check(SWAP_AB[:4] == [0, 1, 3, 2], 'the Swap A/B layout')
        for binds, sides in ((SWAP_AB, (1, 0, 2, 3)), (SWAP_XY, (0, 1, 3, 2)), (GAMECUBE, (1, 3, 0, 2)), (STICK_X, (1, 0, 2, 3)),
                             *((list(o) + SWITCH[4:], tuple(SIDE[i] for i in o)) for o in itertools.permutations(range(4)))):
            c = bytes_of(run(2, binds, 'common:' + COMMON)[0])
            check(c[100] == 2 * 17 + binds[0] and c[310:314] == diamond(*sides), f'{binds[:4]}: {list(c[310:314])}')
        # the Switch's face with A moved
        c = bytes_of(run(0, LABELS, 'common:' + COMMON)[0])
        check(c[100] == 0, "the Switch's icon of the input A is on")
        # the keyboard's
        c = bytes_of(run(5, SWITCH, 'common:' + COMMON)[0])
        check(c[100] == ord('E') and c[200] == 120 and c[300:302] == b'Q\0', "the keys, and the movement keys' image")
        c = bytes_of(run(5, SWITCH, 'common:' + COMMON, keys_=[0x99] + KEYS[1:], move=[ord('I'), 1, 2, 3])[0])
        check(c[100] == 5 * 17 + 1 and c[200] == ord('S'), "a key without a picture shows the pad's; other movement keys the stick")

        # a mod's files
        mod = d / 'mod.zs'
        mod.write_bytes(restbl({FONTS[0]: 9000, 'Other/File.zs': 77}))
        answers = run(1, LABELS, *(f'mod:{k}={mod}' for k in every[:4]))
        check(answers[1:] == ['-'] * 3, "a mod's own font and texts")
        t = table_of(bytes_of(answers[0]))
        check([t[zlib.crc32(f[:-3].encode())] for f in FONTS] == [9000, 2000 + want[1]] and t[zlib.crc32(b'Other/File')] == 77,
              "a mod's table with the entries raised")
        check(run(1, LABELS, FONTS[0].lower(), f'mod:{TABLE.lower()}={mod}')[1] != '-' and
              table_of((d / 'made/rsizetable.zs').read_bytes())[zlib.crc32(b'Other/File')] == 77, "a mod's table asked after a font")
        check(run(1, LABELS, f'entry:{FONTS[1]}=2000', 'entry:Other/File.zs=5') == [str(2000 + want[1]), '5'], 'the entry asked')

        # a mod's archives with the game's button font and letters in them, at other places
        texts = {'Dash': 'Dash', 'A': 'A', 'Y': 'Y'}
        game_words, at_words = sarc({'LayoutMsg/DoCommand_00.msbt': msbt(texts)[0], 'LayoutMsg/Z.msbt': msbt({'0': 'z'})[0]})
        letters = [at_words['LayoutMsg/DoCommand_00.msbt'] + msbt(texts)[1][k] for k in 'AY']
        (d / WORDS).write_bytes(game_words)
        old = name(WORDS) + struct.pack('<IIIIII', len(words), 2, 10, 0, 12, 3)
        assert plan.count(old) == 1
        (d / 'prompts/totk.bin').write_bytes(plan.replace(
            old, name(WORDS) + struct.pack('<IIIIII', len(game_words), 2, letters[0], 0, letters[1], 3)))
        mine = {'Y': 'Y', 'Dash': 'Przyspieszaj', 'A': 'A'}
        mod_words, at_mine = sarc({'LayoutMsg/A.msbt': msbt({'0': 'x' * 40})[0], 'LayoutMsg/DoCommand_00.msbt': msbt(mine)[0]})
        places = [at_mine['LayoutMsg/DoCommand_00.msbt'] + msbt(mine)[1][k] for k in 'AY']
        old_font = fonts[0][0][fonts[0][2]:fonts[0][2] + 24]
        mod_font, at_font = sarc({'scft/A.bfotf': b'a larger font' * 90, 'scft/External.bfotf': old_font})
        mods = {FONTS[0]: mod_font, WORDS: mod_words}
        for rel, b in mods.items():
            (d / 'mods' / rel).parent.mkdir(parents=True)
            (d / 'mods' / rel).write_bytes(b)
        ask = [f'mod:{rel.lower()}={d / "mods" / rel}' for rel in mods]
        f, w, t = run(1, LABELS, *ask, TABLE.lower())
        f, w, t = bytes_of(f), bytes_of(w), table_of(bytes_of(t))
        place = (len(mod_font) + 255) // 256 * 256
        check(len(f) == place + len(new_font) and struct.unpack_from('<I', f, 8)[0] == len(f), "a mod's font archive grows by the font")
        check(struct.unpack_from('<II', f, 0x20 + 16 + 8) == tuple(v - struct.unpack_from('<I', f, 12)[0] for v in (place, len(f))),
              'its button font is the build\'s')
        check(f[at_font['scft/A.bfotf']:len(mod_font)] == mod_font[at_font['scft/A.bfotf']:], "the mod's other fonts are its own")
        check(t[zlib.crc32(FONTS[0][:-3].encode())] >= 1000 + len(f) - len(fonts[0][0]), 'the entry has room for both')
        check([struct.unpack_from('<H', w, p)[0] for p in places] == [0x4000 + 17, 0x4000 + 17 + 3], "a mod's texts: the letters")
        check(sum(a != b for a, b in zip(w, mod_words)) <= 4 and len(w) == len(mod_words), 'its words stay')
        run(1, LABELS, *ask, fresh=False)
        check(run.log.count('as made before') == 2, "a mod's: made once: " + run.log)
        a = run(1, LABELS, *ask, 'live:Ae040', live='1')
        check(a[2:] == [f'{0xF700 + 32:x}'], f"a mod's font with the build's icons: they change while the game runs: {a}")
        # another button font, letters the mod reworded: as the mod has them
        (d / 'mods' / FONTS[0]).write_bytes(mod_font.replace(old_font, old_font[::-1]))
        (d / 'mods' / WORDS).write_bytes(sarc({'LayoutMsg/DoCommand_00.msbt': msbt({'A': 'AA', 'Y': 'X'})[0]})[0])
        check(run(1, LABELS, *ask) == ['-', '-'], "a mod's own icons and letters stay")
        for cut in range(0, len(mod_words), 37):
            (d / 'mods' / WORDS).write_bytes(mod_words[:cut])
            run(1, LABELS, ask[1])   # (a damaged one is read safely)
        for rel in mods:
            (d / 'mods' / rel).unlink()
        (d / WORDS).write_bytes(words)
        (d / 'prompts/totk.bin').write_bytes(plan)

        # ---- changed while the game runs
        def controls(binds, keys_=KEYS, move=WASD):
            return ','.join(map(str, ['', *binds, *keys_, *move]))

        def pane(kind, side, dirty):   # (what V says of a pane on this side)
            return f'{10 * kind + side:g}/{side}/{4 + side if kind == 1 else 0}/{side if kind == 2 else -1}/{dirty}'

        def on(sides, dirty=0, was=None):   # (every pane, with A, B, X and Y on these sides; dirty: those that moved)
            return ' '.join(pane(k, s, int(was is not None and was[b] != s)) for b, s in enumerate(sides) for k in range(3))

        served = run(0, SWITCH, *every, live='1')
        check(all(a != '-' for a in served), "the Switch's face on the default controls: its files are served, to change")
        w, c = bytes_of(served[3]), bytes_of(served[4])
        check(struct.unpack_from('<HH', w, 10) == (LETTER, LETTER + 3) and struct.unpack_from('<H', c, 300)[0] == LETTER + 1,
              'the letters are codes of their own')
        check(c[100:164] == b'A' * 64 and c[310:314] == OWN, "the images and the diamond are the game's")
        font = 'live:'
        a = run(0, SWITCH, *every, font + 'Aa760 Aa763 Ae040 Ae06f Aa764 A41 T1 T200000000 ' + f'F1{controls(LABELS)} Aa760 Ae040 '
                'T1 T1 T149999998 T1 T1000000000 ' + f'F1{controls(LABELS)} T1 F5{controls(SWITCH)} Aa760 Aa761 Ae040 T1', live='1')[5:]
        check(a == [f'{0x4001:x}', f'{0x4002:x}', 'f701', 'e06f', 'a764', '41', 'again 0', 'again 0', 'face 1',
                    f'{0x4000 + 17:x}', 'f720', 'again 1', 'again 0', 'again 0', 'again 1', 'again 0', 'face 1', 'again 0', 'face 5', '45', '51',
                    f'{0xF700 + 5 * 32 + ord("E"):x}', 'again 1'], f'the codes and the resets: {a}')
        # a mod's font has none of the build's icons
        a = run(1, LABELS, f'mod:{FONTS[0].lower()}={d / "x"}', FONTS[1].lower(), font + 'Ae040 Aa760', live='1')
        check(a[2:] == ['e040', f'{0x4000 + 17:x}'], "a mod's font: the game's own codes")
        # the images and the diamond, where the game has them
        first = f'B V C V F1{controls(LABELS)} V C V V F2{controls(SWITCH)} C V'
        a = run(0, SWITCH, *every, font + first, live='1')[5:]
        sides = (1, 0, 3, 2)
        check(a == ['built', f'{ord("A")} 0 ' + on(range(4)), 'calculated', f'{ord("A")} 0 ' + on(range(4)), 'face 1', '17 64 ' + on(range(4)),
                    'calculated', '17 64 ' + on(sides, was=range(4)), '17 64 ' + on(sides), 'face 2', 'calculated',
                    f'{2 * 17 + 1} 128 ' + on(range(4), was=sides)], '\n'.join(a))
        # every order of the four, from a start on another; a layout built again after a change starts from the start's sides
        for order in itertools.permutations(range(4)):
            to = tuple(SIDE[i] for i in order)
            a = run(1, LABELS, *every, font + f'B F2{controls(list(order) + SWITCH[4:])} C V B C V', live='1')[5:]
            check(a[3].split(' ', 2)[2] == on(to, was=sides) and a[6].split(' ', 2)[2] == on(to, was=sides), f'{order}: {a}')
            check(a[3].split()[0] == a[6].split()[0] == str(2 * 17 + order[0]), "the archive read again: the images again")
        # the keyboard's: the keys, the movement keys' picture, the diamond as on the Switch; and back
        a = run(1, LABELS, *every, font + f'B F5{controls(LABELS)} C V F0{controls(SWITCH)} C V', live='1')[5:]
        check(a[3] == f'{ord("E")} 128 ' + on(range(4), was=sides) and a[6] == f'{ord("A")} 256 ' + on(range(4)), f'the keyboard: {a}')
        # the game builds the layout without the texts of the other languages (T_GuideA_TW in English): the others move; without
        # another pane it is not the layout known, and nothing does
        a = run(0, SWITCH, *every, font + f'O1 B F1{controls(LABELS)} C V', live='1')[5:]
        want = ' '.join(pane(k, b if k == 1 else s, int(k != 1 and b != s)) for b, s in enumerate(sides) for k in range(3))
        check(a[4] == '17 64 ' + want, f"without another language's texts: {a}")
        a = run(0, SWITCH, *every, font + f'O0 B F1{controls(LABELS)} C V', live='1')[5:]
        check(a[4] == '17 64 ' + on(range(4)), f'without its plain panes: {a}')
        # what an animation has set, and an image that is not the build's, stay
        a = run(0, SWITCH, *every, font + f'B W0 X F1{controls(LABELS)} C V', live='1')[5:]
        check(a[5].startswith(f'{ord("x")} 0 777/1/0/-1/1 '), f'not what is known: {a}')

        # another version's bytes, where the build read others
        other = bytearray(common)
        other[120] ^= 1
        other[310] = 9
        (d / 'shape.bin').write_bytes(other)
        run(1, LABELS, f'put:{COMMON}={d / "shape.bin"}')
        c = (d / 'shape.bin.out').read_bytes()
        check(c[100:164] == other[100:164] and c[310:314] == bytes([9, *OWN[1:]]) and c[300] == 18, 'only what is known is written over')
        (d / COMMON).write_bytes(common + b'!')
        check(run(1, LABELS, 'common:' + COMMON) == ['-'], 'another size: not the archive read')
        damaged = bytearray(fonts[0][0])
        damaged[0x41] ^= 1
        (d / FONTS[0]).write_bytes(damaged)
        check(run(1, LABELS, FONTS[0].lower()) == ['-'], 'another font in the archive')
        (d / FONTS[0]).write_bytes(fonts[0][0])
        (d / TABLE).write_bytes(restbl({FONTS[0]: 1000}))
        check(run(1, LABELS, TABLE.lower(), FONTS[0].lower()) == ['-', '-'], 'no room in the table: no font')
        (d / TABLE).write_bytes(game_table)

        # totk.bin damaged: cut short anywhere, or a place past its file's end
        for n in (*range(0, 1600, 61), *range(1600, len(plan), 501)):
            (d / 'prompts/totk.bin').write_bytes(plan[:8] + struct.pack('<I', n) + plan[12:n] if n >= 12 else plan[:n])
            check(run(1, LABELS, *every) == ['-'] * 5, f'a list of {n} bytes')
        at = plan.index(struct.pack('<IIQ', 100, 0, fnv(common[100:164])))
        for place in (len(common) - PICTURE + 1, 0xFFFFFFF0):
            (d / 'prompts/totk.bin').write_bytes(plan[:at] + struct.pack('<I', place) + plan[at + 4:])
            check(run(1, LABELS, *every) == ['-'] * 5, 'an image past the end')
    print("ok: Tears of the Kingdom's button prompts")


if __name__ == '__main__':
    main()
