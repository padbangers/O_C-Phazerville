#!/bin/zsh
# Baut die O.R.N.8-Multiboot-Firmware (Teensy 4.1).
# Reihenfolge ist wichtig: T41_MTP fügt am Ende alle drei Slots zu einer .hex zusammen.
#
# Das Laufwerk ist exFAT: macOS legt dort zu jeder Datei eine "._"-Datei an,
# die der Compiler sonst als Quellcode einliest. Deshalb vor jedem Build löschen.
set -e
cd "${0:A:h}"

find . -name '._*' -type f -delete

cd software
pio run -e T41
pio run -e T41_audio
pio run -e T41_MTP

# newest image (older/dirty builds may still be lying around)
ls -t o_C-phazerville-*.hex | head -1
