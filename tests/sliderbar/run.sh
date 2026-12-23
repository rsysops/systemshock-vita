#!/usr/bin/env bash
# Builds and runs the in-game menu bars' arithmetic test (sliderbar.h: the
# defaults' marks, the rounding both ways, one value a press on the look
# speeds). Usage: tests/sliderbar/run.sh
set -euo pipefail

cd "$(dirname "$0")/../.."

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

gcc -O2 -Wall -Wextra -Isrc/Libraries/H -Isrc/GameSrc/Headers -Isrc/MacSrc tests/sliderbar/sliderbar_test.c -o "$OUT/sliderbar_test"
"$OUT/sliderbar_test"
