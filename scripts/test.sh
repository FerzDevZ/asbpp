#!/usr/bin/env bash
# Local build + test without CMake (CMake is used for the real adapters).
set -euo pipefail
cd "$(dirname "$0")/.."

OUT=build
mkdir -p "$OUT"

CXX=${CXX:-g++}
FLAGS=(-std=c++17 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Iinclude)

echo "== compiling core + tests =="
"$CXX" "${FLAGS[@]}" src/core/engine.cpp src/core/config.cpp tests/main.cpp -o "$OUT/asbpp_tests"

echo "== running tests =="
"$OUT/asbpp_tests"
