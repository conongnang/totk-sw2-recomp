#!/bin/bash
# The game built natively for Linux x86-64 from your own dump, with nothing but python3, curl and zstd on the PC: tools.lock's
# compilers, Rust and libraries are downloaded into work/ (each checked by its SHA-256). No root.
#   scripts/build_linux.sh <game.nup> [out folder, default work/game]
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
nup=$(readlink -f "${1:?usage: scripts/build_linux.sh <game.nup> [out]}"); out=$(readlink -m "${2:-work/game}")
unset EMSDK
export LONGSHOT_CACHE="$PWD/work/cache" LONGSHOT_DEV_HOME="$PWD/work/devhome" CARGO_HOME="$PWD/work/cargo-home"
mkdir -p work
python3 -I scripts/longshot_builder.py link-tools work/linktools
python3 -I scripts/longshot_builder.py build --target linux --profile release --linker "$PWD/work/linktools/llvm/bin/clang" \
    --sysroot "$PWD/work/linktools/sysroot" --cache work/lbcache --out work/bootstrap/longshot-builder
builder="$PWD/work/bootstrap/longshot-builder"
cargo=$(find "$PWD/work/lbcache" -maxdepth 4 -path '*/bin/cargo' -type f | head -n 1)
export LONGSHOT_CARGO="$cargo" LONGSHOT_BUILD="$builder" PATH="$(dirname "$cargo"):$PATH"
python3 -I scripts/dev.py tools
python3 -I scripts/dev.py cargo -- run -q --release --locked -p gen-shaders -- all --pinned
"$builder" check --game "$nup" --output text
"$builder" dev build --game "$nup" --out "$out" --work work/build --root . --no-prepare-shaders --output text
