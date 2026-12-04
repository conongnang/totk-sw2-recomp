"""TotK's HUD and menu layouts for another screen shape (host/totk_layout.c): its SARC reader, pane lookup and edits run
over a made-up archive of three layouts (tests/totk_layout_test.c) for a 21:9 and a 16:10 picture, with the HUD at the
edges and in the middle 16:9, and a value that is not the shipped one left as it is. No game file.

python -I -B tests/test_totk_layout.py [--cc clang]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='cc')
    args = parser.parse_args()
    source = (ROOT / 'host/totk_layout.c').read_text(encoding='utf-8')
    # (the file's pure part: from its constants to the game folder's helper, before the host's calls)
    chunk = source[source.index('#define SIXTEEN_NINE'):source.index('/* The game folder, with its separator */')]
    with tempfile.TemporaryDirectory(prefix='totk-layout-') as tmp:
        directory = Path(tmp)
        (directory / 'totk_layout.inc').write_text(chunk, encoding='utf-8')
        exe = directory / 'totk_layout.exe'
        subprocess.run([args.cc, '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
                        '-I' + str(directory), str(ROOT / 'tests/totk_layout_test.c'), '-lm', '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
