#!/bin/sh
# Builds the C++ core as WebAssembly with plain clang (no Emscripten), and the tests.
#
#   cpp/build.sh            build/verdant-core.wasm and build/verdant-test.wasm
#   cpp/build.sh native     also build/verdant-native (the core as a native program)
#   SIMD=0 cpp/build.sh     without wasm SIMD (for browsers before Safari 16.4 / iOS 16.4)
#
# Needs clang and wasm-ld 16+ and a wasm32-wasi sysroot with libc++ (on Debian and
# Ubuntu: apt install clang lld wasi-libc libc++-dev-wasm32 libclang-rt-dev-wasm32).
# Set CXX or WASI_SYSROOT to use others.
set -eu
cd "$(dirname "$0")"
CXX=${CXX:-clang++}
OUT=build
mkdir -p "$OUT"

SYSROOT=""
if [ -n "${WASI_SYSROOT:-}" ]; then SYSROOT="--sysroot=$WASI_SYSROOT"; fi

# Shared flags. -ffp-contract=off keeps a*b+c as two roundings, as JavaScript does:
# a fused multiply-add would change the last bit and the plant with it.
COMMON="-std=c++20 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -fno-fast-math -Wall -Wextra -Wno-missing-field-initializers"

# 128-bit SIMD (on in every current browser: Chrome 91, Firefox 89, Safari 16.4).
# Vectorising never reorders the arithmetic here (no -ffast-math, no FMA), so the
# output is the same bits with it or without (test/parity.mjs passes on both).
SIMDFLAG="-msimd128"
if [ "${SIMD:-1}" = 0 ]; then SIMDFLAG=""; fi

# The wasm module: a reactor (a library with no main), no start files, no libc++
# library (headers only; src/rt.cpp gives what the headers need), no imports.
WASM="--target=wasm32-wasi $SYSROOT $COMMON $SIMDFLAG -nostartfiles -nostdlib++ -mexec-model=reactor
  -Wl,--no-entry -Wl,--strip-all -Wl,--gc-sections -Wl,--export=__heap_base"

CORE_SRC="src/fdlibm.cpp src/rt.cpp src/params.cpp src/support.cpp src/organs.cpp src/organset.cpp src/grow.cpp src/grow_shed.cpp src/grow_wood.cpp src/grow_tubes.cpp src/grow_woodmesh.cpp src/grow_foliage.cpp src/grow_foliage_pass.cpp src/grow_repro.cpp src/grow_crop.cpp src/grow_clusters.cpp src/pack.cpp src/pool.cpp src/form.cpp src/core.cpp"

# shellcheck disable=SC2086
$CXX $WASM -o "$OUT/verdant-core.wasm" $CORE_SRC
# shellcheck disable=SC2086
$CXX $WASM -o "$OUT/verdant-test.wasm" $CORE_SRC test/math_exports.cpp test/base_exports.cpp test/core_exports.cpp

if [ "${1:-}" = native ]; then
  # shellcheck disable=SC2086
  $CXX $COMMON -o "$OUT/verdant-native" src/fdlibm.cpp src/params.cpp src/support.cpp src/organs.cpp src/organset.cpp src/grow.cpp src/grow_shed.cpp src/grow_wood.cpp src/grow_tubes.cpp src/grow_woodmesh.cpp src/grow_foliage.cpp src/grow_foliage_pass.cpp src/grow_repro.cpp src/grow_crop.cpp src/grow_clusters.cpp src/pack.cpp src/pool.cpp src/form.cpp src/core.cpp test/native_main.cpp
fi

for f in "$OUT"/*.wasm; do
  printf '%s %s bytes\n' "$f" "$(wc -c < "$f" | tr -d ' ')"
done
