#!/usr/bin/env python3
"""Melengkapi profil PGO (.gcda) dengan catatan ringkasan.

    python3 tools/profile-summary.py FOLDER_PROFIL

__gcov_info_to_gcda (dipakai pcrun.cpp, tanpa sistem berkas) tidak menulis
GCOV_TAG_OBJECT_SUMMARY. Tanpa catatan itu GCC mengabaikan semua hitungan tanpa
peringatan apa pun: kodenya sama dengan kode tanpa profil (build 20-31).
Isinya: jumlah sesi, dan hitungan terbesar di SELURUH program (batas "panas"
dihitung darinya). Aman dijalankan berulang.
"""
import os
import struct
import sys

FUNCTION, SUMMARY = 0x01000000, 0xA1000000


def records(d):
    at = 12 + 4  # magic, versi, stempel, checksum
    while at + 8 <= len(d):
        tag, size = struct.unpack_from("<Ii", d, at)
        if tag == 0:
            break
        body = max(size, 0)  # negatif: semua hitungan nol, tanpa isi
        yield tag, at, at + 8, body
        at += 8 + body


def main(folder):
    files = sorted(f for f in os.listdir(folder) if f.endswith(".gcda"))
    data, top, ran, total = {}, 0, 0, 0
    for f in files:
        d = open(os.path.join(folder, f), "rb").read()
        if d[:4] != b"adcg":
            sys.exit(f"bukan gcda little-endian: {f}")
        data[f] = d
        for tag, _, body, size in records(d):
            if tag == FUNCTION:
                total += 1
            elif tag != SUMMARY and size:
                counts = struct.unpack_from("<%dq" % (size // 8), d, body)
                ran += any(counts)
                top = max(top, *counts)
    if not top:
        sys.exit("profil kosong: tidak ada satu pun hitungan")
    for f, d in data.items():
        old = next(((at, body + size) for tag, at, body, size in records(d) if tag == SUMMARY), (16, 16))
        new = d[:old[0]] + struct.pack("<IiII", SUMMARY, 8, 1, min(top, 0xFFFFFFFF)) + d[old[1]:]
        if new != d:
            open(os.path.join(folder, f), "wb").write(new)
    print(f"   profil: {len(files)} berkas, {ran} dari {total} fungsi pernah jalan, hitungan terbesar {top}")


main(sys.argv[1])
