#!/usr/bin/env bash
# Builds ASBPP.so for open.mp (64-bit by default, 32-bit with --32).
# Fetches the SDK into .deps/ on first run.
# Usage: ./scripts/build-openmp.sh [--32] [output-dir]
set -euo pipefail
cd "$(dirname "$0")/.."

ARCH=64
OUT=build
for arg in "$@"; do
  case "$arg" in
    --32) ARCH=32 ;;
    *) OUT="$arg" ;;
  esac
done

DEPS=.deps
SDK=$DEPS/open.mp-sdk
CXX=${CXX:-g++}

mkdir -p "$OUT"

if [ ! -d "$SDK/include" ]; then
  echo "fetching open.mp SDK into $SDK"
  mkdir -p "$DEPS"
  git clone -q --depth 1 https://github.com/openmultiplayer/open.mp-sdk.git "$SDK"
  git -C "$SDK" submodule update --init --depth 1 --recursive -q
fi

if [ ! -d "$DEPS/compiler/source/amx" ]; then
  echo "fetching Pawn compiler headers into $DEPS/compiler"
  git clone -q --depth 1 https://github.com/openmultiplayer/compiler.git "$DEPS/compiler"
fi

if [ ! -d "$DEPS/pawn-natives" ]; then
  echo "fetching pawn-natives into $DEPS/pawn-natives"
  git clone -q --depth 1 https://github.com/openmultiplayer/pawn-natives.git "$DEPS/pawn-natives"
fi

INCLUDES=(
  -Iinclude
  -isystem "$SDK/include"
  -isystem "$SDK/lib/glm"
  -isystem "$SDK/lib/robin-hood-hashing/src/include"
  -isystem "$SDK/lib/span-lite/include"
  -isystem "$SDK/lib/string-view-lite/include"
  -isystem "$DEPS"
  -isystem "$DEPS/compiler/source"
  -isystem "$DEPS/compiler/source/linux"
)

ARCH_FLAGS=()
if [ "$ARCH" = "32" ]; then
  if ! echo 'int main(){return 0;}' | "$CXX" -m32 -x c++ - -o /dev/null 2>/dev/null; then
    echo "error: no 32-bit toolchain. Install g++-multilib (Debian/Ubuntu) and retry." >&2
    exit 2
  fi
  ARCH_FLAGS=(-m32)
fi

echo "compiling $OUT/ASBPP.so (${ARCH}-bit)"
"$CXX" -std=c++17 -O2 -fPIC -shared "${ARCH_FLAGS[@]}" \
  -Wall -Wextra -Wpedantic -Wshadow -Wno-attributes -Wno-unused-parameter \
  "${INCLUDES[@]}" \
  src/core/engine.cpp src/core/config.cpp platforms/openmp/component.cpp \
  -o "$OUT/ASBPP.so"

if [ "$ARCH" = "32" ]; then
  file "$OUT/ASBPP.so" | grep -qE "80386|i386" || {
    echo "expected a 32-bit library, got: $(file -b "$OUT/ASBPP.so")"
    exit 1
  }
  echo "ok: $OUT/ASBPP.so (32-bit; not executed here)"
else
  echo "compiling $OUT/load_component"
  "$CXX" -std=c++17 -w "${INCLUDES[@]}" \
    tests/load_component.cpp -ldl -o "$OUT/load_component"
  "$OUT/load_component" "$OUT/ASBPP.so"
fi
