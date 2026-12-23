#!/bin/bash
# The fast TEV shaders (patch 0010) draw what the old ones drew: Mesa's software
# GPU in WSL, random TEV set-ups. Needs libegl-dev and libgl-dev.
#   tools/tests/tev-fast/run.sh [set-ups per process] [first seed]   (8 processes, 8 seeds)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
libdol="${LIBDOL:-$HOME/nx/libdol-nx}"
out="${TEST_OUT:-$HOME/basara3-tests/tev-fast}"
mkdir -p "$out"
g++ -std=c++20 -O1 -Wall -Wextra -I"$libdol/include" "$here/main.cpp" "$libdol/src/format/gx/tev.cpp" -lEGL -o "$out/tev-fast"
cd "$out"
uam=/opt/devkitpro/tools/bin/uam
if [ -x $uam ]; then
    ./tev-fast --sizes $uam
    ./tev-fast --uam $uam 60 1 & u1=$!
    ./tev-fast --uam $uam 60 2 & u2=$!
    wait $u1; wait $u2
fi
export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe
pids=()
for i in 0 1 2 3 4 5 6 7; do
    LP_NUM_THREADS=1 ./tev-fast "${1:-450}" $((${2:-1} + i)) > "seed$i.txt" 2>&1 &
    pids+=($!)
done
failed=0
for i in "${!pids[@]}"; do
    wait "${pids[$i]}" || failed=1
    tail -n +2 "seed$i.txt"
done
exit $failed
