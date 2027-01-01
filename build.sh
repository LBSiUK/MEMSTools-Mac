#!/bin/bash
# Builds the helper binaries and the Python environment that the scripts in bin/ use.
#
#   ./build.sh          build into bin/ and bin/auto/ (where the scripts expect them)
#   ./build.sh <dir>    build everything into <dir> instead, to try a build without
#                       replacing binaries that already work
#
# Needs: Xcode command line tools (clang, swiftc), python3, Wine unpacked in ./wine,
# and Homebrew llvm + lld (winegcc uses them to link the Windows helper):
#   brew install llvm lld
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
if [ $# -ge 1 ]; then mkdir -p "$1"; BIN="$(cd "$1" && pwd)"; AUTO="$BIN"; else BIN="$HERE/bin"; AUTO="$HERE/bin/auto"; fi

echo "== libserialfix.dylib (serial shim, inserted into Wine)"
# x86_64 is the one Wine loads (it runs under Rosetta); arm64 is built too so the
# insert does not fail in native helpers that inherit DYLD_INSERT_LIBRARIES.
clang -arch x86_64 -arch arm64 -dynamiclib -O2 -Wall -o "$BIN/libserialfix.dylib" "$HERE/bin/src/serialfix.c"

echo "== wclick.exe (drives the tools' windows from inside Wine)"
PATH="/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/lld/bin:$PATH" \
    "$HERE/wine/bin/winegcc" -b x86_64-windows -mconsole -O2 -o "$BIN/wclick.exe" "$HERE/bin/src/wclick.c" -luser32

echo "== winlist (lists macOS windows with their ids, for screencapture -l)"
swiftc -O "$HERE/bin/auto/winlist.swift" -o "$AUTO/winlist"

echo "== Python environment (pillow for boxes.py, capstone for m68.py)"
python3 -m venv "$AUTO/venv"
"$AUTO/venv/bin/pip" install --quiet --disable-pip-version-check -r "$HERE/requirements.txt"

echo "Built into $BIN"
