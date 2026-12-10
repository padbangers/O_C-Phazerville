#!/bin/zsh
# Builds and runs the host tests of the BeatCount applet logic.
set -e
cd "${0:A:h}"
OUT="${TMPDIR:-/tmp}/beatcount_test"
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -I../../src/applets beatcount_test.cpp -o "$OUT"
"$OUT"
