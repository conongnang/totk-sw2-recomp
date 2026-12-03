"""Exercise the actual delay, standard reverb, light limiter, biquad filter and buffer mixer HLEs and the mixer's effect
pass with synthetic signals; no game or audio device.

The calls are host/nn_audio.c's own ("other effects", "the SDK's other effects"), the DSP host/audio_effects.c's. The
fixture checks the parameters the SDK's setters would write (the limiter's attack coefficient, the delay's times),
that nothing changes before RequestUpdateAudioRenderer's commit, what each effect does to a signal, removal, a
released mix's effects, and that a game whose AddLightLimiter the host did not see keeps the earlier final-output
limiter calls.

python -I -B tests/test_audio_effects.py [--cc clang] [--source host/nn_audio.c]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]


def function(source, marker):
    start = source.index(marker)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='cc')
    parser.add_argument('--source', type=Path, default=ROOT / 'host/nn_audio.c')
    args = parser.parse_args()
    source = args.source.read_text(encoding='utf-8')
    chunks = [
        source[source.index('#define FRAME'):source.index('/* ---- wave buffers')],
        function(source, 'static void release_wb('),
        source[source.index('/* ---- I3DL2 reverb ('):source.index('/* ---- the mixer')],
        source[source.index('/* ---- parameter updates'):source.index("/* The mixer's next deadline.")],
        source[source.index('/* ---- other effects'):source.index('/* ---- I3DL2 reverb: AddI3dl2Reverb(')],
    ]
    with tempfile.TemporaryDirectory(prefix='audio-effects-') as tmp:
        directory = Path(tmp)
        (directory / 'audio_effects.inc').write_text('\n'.join(chunks), encoding='utf-8')
        exe = directory / 'audio_effects.exe'
        subprocess.run([args.cc, '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-include', str(ROOT / 'gpu/vk/compat/longshot_env.h'), '-include', str(ROOT / 'host/audio_effects.h'),
                        '-Wno-unused-function', '-Wno-unused-variable', '-Wno-unused-parameter',
                        '-I' + str(directory), str(ROOT / 'tests/audio_effects_test.c'), str(ROOT / 'host/audio_effects.c'),
                        '-lm', '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
