#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -I main -I ../micro-bridge/src -I ../../include tests/test.cpp -o "$out/test"
mkdir "$out/main"
cp main/type.bin "$out/main"
cd "$out"
./test
if [ -n "${PREVIEW_DIR:-}" ]; then cp *.ppm "$PREVIEW_DIR/"; fi
