#!/usr/bin/env bash
# Compiles the Pawn include in all three modes with pawncc 3.10.11.
# Fetches the compiler and the open.mp includes into .deps/ on first run.
set -euo pipefail
cd "$(dirname "$0")/.."

DEPS=.deps
PC=$DEPS/pawncc
OMP_INC=$DEPS/openmp-includes
OUT=${1:-build/pawn}

mkdir -p "$OUT"

if [ ! -x "$PC/bin/pawncc" ]; then
  echo "fetching pawncc 3.10.11"
  mkdir -p "$DEPS" "$PC"
  curl -sL -o "$DEPS/pawncc.tar.gz" \
    https://github.com/openmultiplayer/compiler/releases/download/v3.10.11/pawnc-3.10.11-linux.tar.gz
  tar xzf "$DEPS/pawncc.tar.gz" -C "$PC" --strip-components=1
fi

if [ ! -f "$OMP_INC/a_samp.inc" ]; then
  echo "fetching open.mp includes"
  mkdir -p "$DEPS" "$OMP_INC"
  curl -sL -o "$DEPS/omp-server.tar.gz" \
    https://github.com/openmultiplayer/open.mp/releases/download/v1.6.7.3218/open.mp-linux-x86-dynssl.tar.gz
  tar xzf "$DEPS/omp-server.tar.gz" -C "$DEPS" --strip-components=3 --wildcards \
    '*/qawno/include/*' 2>/dev/null || true
  if [ ! -f "$OMP_INC/a_samp.inc" ]; then
    # Fallback: extract with an explicit path layout.
    rm -rf "$DEPS/omp-extract"
    mkdir -p "$DEPS/omp-extract"
    tar xzf "$DEPS/omp-server.tar.gz" -C "$DEPS/omp-extract"
    cp -r "$DEPS/omp-extract/Server/qawno/include/." "$OMP_INC/"
  fi
fi

export LD_LIBRARY_PATH="$PC/lib"

fail=0
for mode in default optional streamer; do
  case "$mode" in
    default)  DEFINES=() ;;
    optional) DEFINES=(-DASBPP_OPTIONAL) ;;
    streamer) DEFINES=(-DASBPP_USE_STREAMER) ;;
  esac

  echo "== $mode =="
  if "$PC/bin/pawncc" tests/pawn/compile_harness.pwn "${DEFINES[@]}" \
      -i"$OMP_INC" -ipawn -o"$OUT/harness_$mode.amx" -d3 >"$OUT/$mode.log" 2>&1; then
    echo "ok: $OUT/harness_$mode.amx"
  else
    echo "failed, see $OUT/$mode.log"
    grep -E "error" "$OUT/$mode.log" | head -10
    fail=1
  fi
done

exit $fail
