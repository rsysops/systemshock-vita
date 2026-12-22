#!/usr/bin/env bash
# Builds and runs the volumes' arithmetic test (round trip through a quest
# variable, the stretched music bar). Usage: tests/volume/run.sh
set -euo pipefail

cd "$(dirname "$0")/../.."

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

FIX=src/Libraries/FIX/Source
INCLUDES=(-I"$FIX" -Isrc/Libraries/H -Isrc/Libraries/LG/Source -Isrc/Libraries/LG/Source/LOG/src
          -Isrc/GameSrc/Headers -Isrc/MacSrc)
SOURCES=("$FIX/fix.c" "$FIX/fix_sqrt.c" "$FIX/MakeTables.c" src/Libraries/LG/Source/LOG/src/log.c
         tests/volume/volume_test.c)

gcc -O2 -fcommon "${INCLUDES[@]}" "${SOURCES[@]}" -lm -o "$OUT/volume_test"
"$OUT/volume_test"
