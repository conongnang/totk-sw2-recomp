#!/bin/bash
# The game built natively for Linux x86-64 from your own dump, with Python 3.11+, curl, zstd and a C compiler (cc, ld and
# glibc's headers: Ubuntu's build-essential) on the PC: it links the build's own helper programs. tools.lock's compilers,
# Rust and libraries are downloaded into work/ (each checked by its SHA-256). No root.
#   scripts/build_linux.sh <game.nup> [out folder, default work/game]
# LONGSHOT_PROFILE=<profile folder>: the mods and cheats in its mods/ that change the game's code are built in too.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
nup=$(readlink -f "${1:?usage: scripts/build_linux.sh <game.nup> [out]}"); out=$(readlink -m "${2:-work/game}")
unset EMSDK
export LONGSHOT_CACHE="$PWD/work/cache" LONGSHOT_DEV_HOME="$PWD/work/devhome" CARGO_HOME="$PWD/work/cargo-home"
mkdir -p work
# (the scripts need Python 3.11's tomllib; where python3 is older, as on Ubuntu 22.04, a newer one installed beside it)
if ! python3 -c 'import tomllib' 2>/dev/null; then
    for v in 14 13 12 11; do newer=$(command -v "python3.$v") && break; done
    [ -n "$newer" ] || { echo "Python 3.11 or newer is needed (Ubuntu 22.04: sudo apt install python3.11)" >&2; exit 1; }
    mkdir -p work/python; ln -sfn "$newer" work/python/python3; export PATH="$PWD/work/python:$PATH"
fi
python3 -I scripts/longshot_builder.py link-tools work/linktools
python3 -I scripts/longshot_builder.py build --target linux --profile release --linker "$PWD/work/linktools/llvm/bin/clang" \
    --sysroot "$PWD/work/linktools/sysroot" --cache work/lbcache --out work/bootstrap/longshot-builder
builder="$PWD/work/bootstrap/longshot-builder"
cargo=$(find "$PWD/work/lbcache" -maxdepth 4 -path '*/bin/cargo' -type f | head -n 1)
export LONGSHOT_CARGO="$cargo" LONGSHOT_BUILD="$builder" PATH="$(dirname "$cargo"):$PATH"
python3 -I scripts/dev.py tools
python3 -I scripts/dev.py cargo -- run -q --release --locked -p gen-shaders -- all --pinned
"$builder" check --game "$nup" --output text
"$builder" dev build --game "$nup" --out "$out" --work work/build --root . --no-prepare-shaders --output text ${LONGSHOT_PROFILE:+--profile "$(readlink -f "$LONGSHOT_PROFILE")"}
