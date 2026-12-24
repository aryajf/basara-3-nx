#!/bin/bash
# Runs of draws kept in the GPU's memory between frames (patch 0013) draw what
# reading the lists again draws, memory written over in between included. In WSL.
#   tools/tests/kept-runs/run.sh [scenes per process] [first seed]   (6 processes, 6 seeds)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
libdol="${LIBDOL:-$HOME/nx/libdol-nx}"
xxhash="${XXHASH:-$HOME/nx/basara3-nx/build/_deps/wiinx_xxhash_headers-src}"
out="${TEST_OUT:-$HOME/basara3-tests/kept-runs}"
mkdir -p "$out"
sources=("$here/main.cpp" "$libdol"/src/format/gx/{command,state,vertex_stream,tev,vertex,texture}.cpp)
flags=(-std=c++20 -Wall -Wextra -I"$libdol/include" -I"$libdol/src/platform/gpu" -isystem "$xxhash")
g++ "${flags[@]}" -O2 "${sources[@]}" -o "$out/kept-runs" & a=$!
g++ "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined "${sources[@]}" -o "$out/kept-runs-asan" & b=$!
wait $a && wait $b
"$out/kept-runs" --speed
pids=()
for i in 0 1 2 3 4; do
    "$out/kept-runs" "${1:-150}" $((${2:-1} + i)) > "$out/seed$i.txt" 2>&1 &
    pids+=($!)
done
"$out/kept-runs-asan" $((${1:-150} / 8 + 1)) $((${2:-1} + 5)) > "$out/seed5.txt" 2>&1 &
pids+=($!)
failed=0
for i in "${!pids[@]}"; do
    wait "${pids[$i]}" || failed=1
    head -c 3000 "$out/seed$i.txt"
done
exit $failed
