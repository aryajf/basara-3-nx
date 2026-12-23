#!/bin/bash
# The port's own screens drawn on the PC, and the update code's reading of
# GitHub's answers. Needs g++, libjpeg-dev and the assets of a build (or of
# `python3 tools/make-assets.py <repo> <dir>`).
#   tools/tests/frontend/run.sh [assets dir]
set -e
here="$(cd "$(dirname "$0")" && pwd)"
assets="${1:-$HOME/nx/basara3-nx/assets}"
out="${TEST_OUT:-$HOME/basara3-tests/frontend}"
mkdir -p "$out"
g++ -std=gnu++20 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-missing-field-initializers \
    -I"$here/../../../switch/basara3-nx/native" "$here/main.cpp" -o "$out/frontend" -ljpeg
"$out/frontend" "$assets" "$out"
