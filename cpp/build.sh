#!/bin/sh
# Builds the C++ core as WebAssembly with plain clang (no Emscripten).
#
#   cpp/build.sh            build/verdant-core.wasm
#   cpp/build.sh native     also the native library and its check (CMakeLists.txt) in build/native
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
# output is the same bits with it or without (test/golden.mjs passes on both).
SIMDFLAG="-msimd128"
if [ "${SIMD:-1}" = 0 ]; then SIMDFLAG=""; fi

# The wasm module: a reactor (a library with no main), no start files, no libc++
# library (headers only; src/platform/wasm.cpp gives what the headers need), no imports
# but the two hooks.
WASM="--target=wasm32-wasi $SYSROOT $COMMON $SIMDFLAG -nostartfiles -nostdlib++ -mexec-model=reactor
  -Wl,--no-entry -Wl,--strip-all -Wl,--gc-sections -Wl,--export=__heap_base"

# The core's sources (sources.txt, shared with CMakeLists.txt) and the wasm platform.
CORE_SRC="$(grep -v '^#' sources.txt | grep . | tr '\n' ' ') src/platform/wasm.cpp"

# The exports: the C interface (include/verdant.h) less vd_set_hooks (native only: the
# module imports its hooks).
EXPORTS=""
for f in $(grep -oE '\bvd_[a-z_]+ *\(' include/verdant.h | tr -d ' (' | sort -u); do
  [ "$f" = vd_set_hooks ] || EXPORTS="$EXPORTS -Wl,--export=$f"
done

# shellcheck disable=SC2086
$CXX $WASM $EXPORTS -o "$OUT/verdant-core.wasm" $CORE_SRC

if [ "${1:-}" = native ]; then
  # a quick native check with the host compiler; the native libraries are CMakeLists.txt's
  cmake -S . -B "$OUT/native" -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build "$OUT/native" >/dev/null
fi

for f in "$OUT"/*.wasm; do
  printf '%s %s bytes\n' "$f" "$(wc -c < "$f" | tr -d ' ')"
done
