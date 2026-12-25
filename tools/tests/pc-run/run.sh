#!/usr/bin/env bash
# Menjalankan build Switch (ELF yang sama dengan isi .nro) di PC lewat qemu.
# Tanpa gambar: yang diuji adalah crash, macet, simpanan dan kebocoran memori.
#
#   tools/tests/pc-run/run.sh ELF AKAR_SD BERKAS_TOMBOL [detik]
#
# AKAR_SD berisi switch/basara3-nx/{disc,system}, seperti kartu SD. BERKAS_TOMBOL
# boleh ditambah baris selagi berjalan (lihat pcrun.cpp).
# Perlu: apt install g++-aarch64-linux-gnu qemu-user
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=${PCRUN_OUT:-$HOME/basara3-tests/pc/bin}
libnx=${LIBNX:-/opt/devkitpro/libnx}
mkdir -p "$out/inc/sys"
# libnx memakai kunci milik newlib; glibc tidak punya berkasnya.
printf '#pragma once\n#include <stdint.h>\ntypedef uint32_t _LOCK_T;\ntypedef struct { _LOCK_T lock; uint32_t thread_tag; uint32_t counter; } _LOCK_RECURSIVE_T;\ntypedef uint32_t _COND_T;\n' > "$out/inc/sys/lock.h"
if [ ! -x "$out/pcrun" ] || [ "$here/pcrun.cpp" -nt "$out/pcrun" ]; then
    # (libgcov milik devkitA64: menulis profil dari build --profile-build)
    gcov=$(ls /opt/devkitpro/devkitA64/lib/gcc/aarch64-none-elf/*/libgcov.a 2>/dev/null | tail -1)
    aarch64-linux-gnu-g++ -std=gnu++20 -O2 -g -static -pthread -fno-omit-frame-pointer -U_FORTIFY_SOURCE \
        -Wall -Wno-attributes -D__SWITCH__ -I"$out/inc" -isystem "$libnx/include" "$here/pcrun.cpp" ${gcov:+-Wl,-u,__gcov_info_to_gcda "$gcov"} -o "$out/pcrun"
fi
[ -n "$1" ] || exit 0
exec timeout -s KILL "${4:-120}" ${PCRUN_QEMU:-qemu-aarch64} "$out/pcrun" "$1" "$2" "$3"
