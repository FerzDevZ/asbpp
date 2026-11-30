#!/usr/bin/env bash
# Builds ASBPP.so for open.mp. Fetches the SDK into .deps/ on first run.
# Usage: ./scripts/build-openmp.sh [output-dir]
set -euo pipefail
cd "$(dirname "$0")/.."

DEPS=.deps
SDK=$DEPS/open.mp-sdk
CXX=${CXX:-g++}
OUT=${1:-build}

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
  -I"$SDK/include"
  -I"$SDK/lib/glm"
  -I"$SDK/lib/robin-hood-hashing/src/include"
  -I"$SDK/lib/span-lite/include"
  -I"$SDK/lib/string-view-lite/include"
  -I"$DEPS"
  -I"$DEPS/compiler/source"
  -I"$DEPS/compiler/source/linux"
)

echo "compiling $OUT/ASBPP.so"
"$CXX" -std=c++17 -O2 -fPIC -shared \
  -Wall -Wextra -Wpedantic -Wshadow -Wno-attributes \
  -Wno-unused-parameter -isystem "$SDK/include" \
  "${INCLUDES[@]}" \
  src/core/engine.cpp src/core/config.cpp platforms/openmp/component.cpp \
  -o "$OUT/ASBPP.so"

echo "ok: $OUT/ASBPP.so"

echo "compiling $OUT/load_component"
"$CXX" -std=c++17 -w "${INCLUDES[@]}" \
  tests/load_component.cpp -ldl -o "$OUT/load_component"

"$OUT/load_component" "$OUT/ASBPP.so"
