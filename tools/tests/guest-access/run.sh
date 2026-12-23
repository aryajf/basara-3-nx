#!/bin/bash
# The short guest accesses, the slow entry points and the float arithmetic of
# patch 0011 against what they replace: the same AArch64 code the Switch runs,
# under qemu. Needs g++-aarch64-linux-gnu and qemu-user.
#   tools/tests/guest-access/run.sh [accesses per seed] [first seed]   (8 processes)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
libdol="${LIBDOL:-$HOME/nx/libdol-nx}"
out="${TEST_OUT:-$HOME/basara3-tests/guest-access}"
mkdir -p "$out"
awk '/^void MarkExecutableGuardPages/{p=1} p{print} p&&/^}/{exit}' "$libdol/src/cpu/recomp_mod_loader.cpp" > "$out/mark_guard.inc"
flags="-std=c++20 -O2 -w -static -DTARGET_PC -I$out -I$libdol/src/cpu/include -I$libdol/src/platform/include -I$libdol/src/app/include -I$libdol/include -I$libdol/src/platform ${TEST_FLAGS:-}"
aarch64-linux-gnu-g++ $flags "$here/main.cpp" "$libdol/src/cpu/memory.cpp" -o "$out/full" &
a=$!
aarch64-linux-gnu-g++ $flags -DWIINX_SLIM_GUEST_ACCESS_TEST "$here/main.cpp" "$libdol/src/cpu/memory.cpp" \
    "$libdol/src/cpu/guest_slow_access.cpp" -o "$out/slim" &
b=$!
wait $a; wait $b
count="${1:-400000}"
first="${2:-1}"
pids=()
for i in 0 1 2; do
    qemu-aarch64 "$out/full" accesses "$count" $((first + i)) > "$out/full$i.txt" 2>"$out/full$i.err" & pids+=($!)
    qemu-aarch64 "$out/slim" accesses "$count" $((first + i)) > "$out/slim$i.txt" 2>"$out/slim$i.err" & pids+=($!)
done
qemu-aarch64 "$out/slim" values "$count" "$first" > "$out/values.txt" & pids+=($!)
qemu-aarch64 "$out/slim" entries "$count" "$first" > "$out/entries.txt" & pids+=($!)
failed=0
for p in "${pids[@]}"; do wait "$p" || failed=1; done
for i in 0 1 2; do
    if cmp -s "$out/full$i.txt" "$out/slim$i.txt"; then
        echo "akses, benih $((first + i)): sama. $(tail -1 "$out/slim$i.txt")"
    else
        echo "akses, benih $((first + i)): BEDA pertama: $(diff "$out/full$i.txt" "$out/slim$i.txt" | sed -n 2p)"
        failed=1
    fi
done
cat "$out/values.txt" "$out/entries.txt"
exit $failed
