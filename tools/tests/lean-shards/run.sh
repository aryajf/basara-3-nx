#!/bin/bash
# Translated functions before and after tools/lean-shards.py, run under qemu
# from the same random registers and memory; what each leaves must be the same.
# Needs g++-aarch64-linux-gnu, qemu-user and a translated game.
#   tools/tests/lean-shards/run.sh [shards] [rounds] [seed]
set -e
here="$(cd "$(dirname "$0")" && pwd)"
repo="$here/../../.."
libdol="${LIBDOL:-$HOME/nx/libdol-nx}"
game="${GAME:-$HOME/nx/basara3-nx}"
out="${TEST_OUT:-$HOME/basara3-tests/lean-shards}"
shards="${1:-6}"; rounds="${2:-24}"; seed="${3:-1}"
rm -rf "$out"; mkdir -p "$out/lean" "$out/include/lean"
cp "$repo"/switch/basara3-nx/lean/guest_{lean.h,map.inc} "$out/include/lean/"
cp "$here/main.cpp" "$here/values.inc" "$out/"
grep -v "^namespace SystemBridge" "$here/../guest-access/stubs.inc" > "$out/include/stubs.inc"
generated="$game/generated/build_shards/base_common"
originals="$game/lean_orig"
awk '/^void MarkExecutableGuardPages/{p=1} p{print} p&&/^}/{exit}' "$libdol/src/cpu/recomp_mod_loader.cpp" > "$out/mark_guard.inc"
python3 "$here/pick.py" "$originals" "$out" "$shards" "${LINES_EACH:-9000}" "$seed"
flags="-std=gnu++20 -O2 -w -static -ffp-contract=off -march=armv8-a+crc+crypto -DWIINX_SLIM_GUEST_ACCESS_TEST -DWIINX_NO_CALL_HOOK -DWIINX_HOST_NAN \
 -I$out -I$out/include -I$generated -I$libdol/src/cpu/include -I$libdol/src/platform/include -I$libdol/src/app/include -I$libdol/include -I$libdol/src/platform"
host="$flags"
cc=aarch64-linux-gnu-g++
$cc $host -c "$out/main.cpp" -o "$out/main.o" & pids=($!)
$cc $host -c "$libdol/src/cpu/memory.cpp" -o "$out/memory.o" & pids+=($!)
$cc $host -c "$libdol/src/cpu/guest_slow_access.cpp" -o "$out/slow.o" & pids+=($!)
for ((i = 0; i < shards; i++)); do
    python3 "$repo/tools/lean-shards.py" "$out/part$i.cpp" --stdout > "$out/lean/part$i.cpp"
    $cc $host -c "$out/part$i.cpp" -o "$out/old$i.o" & pids+=($!)
    $cc $host -c "$out/lean/part$i.cpp" -o "$out/new$i.o" & pids+=($!)
    while [ "$(jobs -rp | wc -l)" -ge 7 ]; do wait -n || true; done
done
for p in "${pids[@]}"; do wait "$p"; done
# (the general quantised store of the toolkit is not linked: nothing here gets that far)
for v in old new; do
    $cc $host -Wl,--unresolved-symbols=ignore-all "$out"/main.o "$out"/memory.o "$out"/slow.o "$out"/$v[0-9]*.o -o "$out/run_$v"
done
pids=()
for s in 0 1 2; do
    qemu-aarch64 "$out/run_old" "$rounds" "$seed" - $s 3 > "$out/old$s.txt" 2>/dev/null & pids+=($!)
    qemu-aarch64 "$out/run_new" "$rounds" "$seed" - $s 3 > "$out/new$s.txt" 2>/dev/null & pids+=($!)
done
failed=0
qemu-aarch64 "$out/run_new" values 3000000 || failed=1
for p in "${pids[@]}"; do wait "$p" || { echo "program berhenti sendiri"; failed=1; }; done
cat "$out"/old[012].txt | sort > "$out/old.txt"; cat "$out"/new[012].txt | sort > "$out/new.txt"
# A wrong rewrite differs in most of a function's rounds. One round in hundreds
# may differ rightly: a pointer read as a float is about the smallest single
# there is, and products of it are rounded twice by the old form, once by ours.
awk 'NR==FNR{a[$1]=$0;next}
    {n++; split(a[$1],old); d=0
     for(i=2;i<NF;i++) {if(old[i]=="fault") continue; if(old[i]=="crash") {crashed++; break}
         if($i=="crash") {d+=2; break} same++; if(old[i]!=$i) d++}
     if(d==1) edge++
     if(d>1) {bad++; if(bad<=40) printf "BEDA %s (%d kali)\n",$1,d}}
    END{if(crashed) printf "%d fungsi jatuh di kode aslinya sendiri (masukan acak), dibandingkan sampai sana\n",crashed
        printf "%d fungsi, %d jalannya dibandingkan: %d fungsi berbeda, %d beda sekali di tepi bilangan terkecil\n",n,same,bad,edge
        exit bad>0||n==0||edge*25>n}' "$out/old.txt" "$out/new.txt" || failed=1
exit $failed
