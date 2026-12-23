#!/bin/bash
# Host test: a guest thread's function returns while the main thread sleeps.
# Builds the toolkit's own scheduler for this PC twice, without and with
# basara3_threadexit.cpp; the first has to FAIL and the second to PASS.
# Needs patch 0009 in the toolkit and a translated game (RuntimeConfig.h).
set -e
here=$(cd "$(dirname "$0")" && pwd); repo=$(cd "$here/../../.." && pwd)
nx=${NX_ROOT:-$HOME/nx}; r=$nx/libdol-nx; out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
inc="-I$r/src/cpu/include -I$r/src/platform/include -I$r/src/platform -I$r/src/platform/os -I$r/include -I$r/src -I$r/third_party/libco -I$nx/basara3-nx"
# (patch 0004 declares this hook for the Switch only)
echo '#include <cstdint>
struct CpuContext; extern "C" void WiinxGuestInterruptPoll(CpuContext*, bool) __attribute__((weak));' > "$out/pre.h"
cxx="g++ -std=c++20 -O1 -g -w -include $out/pre.h $inc"
gcc -O1 -w -c "$r/third_party/libco/libco.c" -o "$out/libco.o" &
for f in cpu/fiber_manager cpu/host_context platform/os/os_thread platform/os/os_scheduler \
         platform/os/os_sleep platform/os/os_context platform/os/os_alarm; do
    $cxx -c "$r/src/$f.cpp" -o "$out/$(basename $f).o" &
done
$cxx -c "$here/main.cpp" -o "$out/main.o" &
$cxx -c "$repo/switch/basara3-nx/native/basara3_threadexit.cpp" -o "$out/fix.obj" &
for job in $(jobs -p); do wait "$job"; done
g++ "$out"/*.o -o "$out/without" -pthread
g++ "$out"/*.o "$out/fix.obj" -o "$out/with" -pthread
echo "--- without basara3_threadexit.cpp"; before=0; timeout 10 "$out/without" || before=$?
echo "--- with basara3_threadexit.cpp"; after=0; timeout 10 "$out/with" || after=$?
[ "$before" != 0 ] && [ "$after" = 0 ] && echo "OK: the bug reproduces and the fix removes it"
