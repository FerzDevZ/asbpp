#!/usr/bin/env bash
# Builds ASBPP.so as a legacy SA-MP 0.3.7 plugin. SA-MP is 32-bit only, so this
# requires g++-multilib (g++ -m32 must link).
# Usage: ./scripts/build-samp.sh [output-dir]
set -euo pipefail
cd "$(dirname "$0")/.."

DEPS=.deps
SDK=$DEPS/samp-plugin-sdk
OUT=${1:-build}
CXX=${CXX:-g++}

mkdir -p "$OUT"

if [ ! -d "$SDK/amx" ]; then
  echo "fetching SA-MP plugin SDK into $SDK"
  mkdir -p "$DEPS"
  git clone -q --depth 1 https://github.com/AmyrAhmady/samp-plugin-sdk.git "$SDK"
fi

# amx.h needs sclinux.h on Linux; it ships with the Pawn compiler sources.
if [ ! -d "$DEPS/compiler/source" ]; then
  git clone -q --depth 1 https://github.com/openmultiplayer/compiler.git "$DEPS/compiler"
fi

if ! echo 'int main(){return 0;}' | "$CXX" -m32 -x c++ - -o /dev/null 2>/dev/null; then
  echo "error: no 32-bit toolchain. Install g++-multilib (Debian/Ubuntu) and retry." >&2
  exit 2
fi

echo "compiling $OUT/ASBPP.so (32-bit plugin)"
"$CXX" -std=c++17 -O2 -m32 -fPIC -shared -DLINUX \
  -Wall -Wextra -Wshadow -Wno-attributes \
  -Iinclude -I"$SDK" -I"$DEPS/compiler/source/linux" \
  src/core/engine.cpp src/core/config.cpp platforms/samp/plugin.cpp \
  -o "$OUT/ASBPP.so"

file "$OUT/ASBPP.so" | grep -qE "80386|i386" || {
  echo "expected a 32-bit library, got: $(file -b "$OUT/ASBPP.so")"
  exit 1
}

echo "ok: $OUT/ASBPP.so (32-bit)"
nm -D --defined-only "$OUT/ASBPP.so" | grep -E "Supports|Load|AmxLoad" | head -5
