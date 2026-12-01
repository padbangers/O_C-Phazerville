#!/bin/zsh
# Baut und startet die Host-Tests der Octopus-Engine.
set -e
cd "${0:A:h}"
OUT="${TMPDIR:-/tmp}/octopus_engine_test"
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -I../../src/apps octopus_engine_test.cpp -o "$OUT"
"$OUT"
