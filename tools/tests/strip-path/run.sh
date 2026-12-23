#!/bin/bash
# The short way through runs of strips (patch 0010) gives the vertices the long
# way gives: random GX command streams, in WSL.
#   tools/tests/strip-path/run.sh [streams per process] [first seed]   (8 processes, 8 seeds)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
libdol="${LIBDOL:-$HOME/nx/libdol-nx}"
out="${TEST_OUT:-$HOME/basara3-tests/strip-path}"
mkdir -p "$out"
g++ -std=c++20 -O2 -Wall -Wextra ${TEST_FLAGS:-} -I"$libdol/include" -I"$libdol/src/platform/gpu" "$here/main.cpp" \
    "$libdol"/src/format/gx/{command,state,vertex_stream,tev,vertex,texture}.cpp -o "$out/strip-path"
"$out/strip-path" --speed
pids=()
for i in 0 1 2 3 4 5 6 7; do
    "$out/strip-path" "${1:-1500}" $((${2:-1} + i)) > "$out/seed$i.txt" 2>&1 &
    pids+=($!)
done
failed=0
for i in "${!pids[@]}"; do
    wait "${pids[$i]}" || failed=1
    cat "$out/seed$i.txt"
done
exit $failed
