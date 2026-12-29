#!/usr/bin/env bash
# Build Sengoku Basara 3 Utage (S3HJ08) untuk Switch, dari disc milik sendiri.
#
#   tools/build-basara3.sh <disc> [opsi]
#
# <disc> adalah folder disc hasil ekstrak (berisi sys/main.dol dan files/),
# dari tools/extract-disc.ps1. (Pembaca disc libdol-nx belum bisa mendekripsi
# partisi Wii, jadi image .iso diekstrak dulu dengan Dolphin.)
#
#   --nx DIR          checkout toolkit (default ~/nx, lihat tools/setup-wsl.sh)
#   --jobs N          kompilasi paralel (default 4; tiap shard butuh ~1 GB RAM)
#   --stage DIR       susun folder kartu SD di DIR/switch/basara3-nx/ (default: tidak)
#   --recomp DIR      salin kode C++ hasil terjemahan ke DIR untuk dibaca (default: tidak)
#   --translate-threads N  thread translator (default 2; tiap thread butuh GB RAM)
#   --rescan          pindai ulang native (bindings.json) dengan scanner terbaru
#   --skip-translate  hanya build ulang, tanpa menerjemahkan lagi
#   --profile-build   build yang menghitung cabang kode (untuk dilatih di PC, lihat bawah)
#   --no-build        berhenti setelah kode terjemahan siap (tanpa kompilasi)
#
# Hasil: <nx>/basara3-nx/build/basara3-nx.nro. Proyek (recomp.yml, bindings,
# native/) disalin dari switch/basara3-nx/ di repo ini; kode hasil terjemahan
# hanya ada di mesin ini dan tidak pernah di-commit.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/.." && pwd)
template="$repo/switch/basara3-nx"
GAME_ID=S3HJ08
DOL_SHA256=$(sed -n 's/^dol_sha256 = "\([0-9a-f]*\)".*/\1/p' "$template/game.toml")

usage() { sed -n '2,22p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
[ $# -ge 1 ] || usage
disc=$1; shift
NX_ROOT=$HOME/nx
jobs=4
stage=
recomp=
rescan=0
translate=1
build=1
profile_build=0
tthreads=2
while [ $# -gt 0 ]; do
    case $1 in
        --nx) NX_ROOT=$2; shift 2 ;;
        --jobs) jobs=$2; shift 2 ;;
        --stage) stage=$2; shift 2 ;;
        --recomp) recomp=$2; shift 2 ;;
        --translate-threads) tthreads=$2; shift 2 ;;
        --rescan) rescan=1; shift ;;
        --skip-translate) translate=0; shift ;;
        --no-build) build=0; shift ;;
        --profile-build) profile_build=1; shift ;;
        *) usage ;;
    esac
done

export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITA64=$DEVKITPRO/devkitA64
export PATH=$HOME/.dotnet:$PATH DOTNET_ROOT=$HOME/.dotnet
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
# Translator toolkit memakai TreatWarningsAsErrors; peringatan audit NuGet
# (NU1903, YamlDotNet 15.1.2) menghentikan build-nya. Translator hanya membaca
# YAML proyek kita sendiri, jadi audit dimatikan di sini saja.
export NuGetAudit=false
tools=$NX_ROOT/libdol-nx/tools
game=$NX_ROOT/basara3-nx

[ -x "$tools/wiinx-build" ] || { echo "toolkit tidak ada di $NX_ROOT: jalankan tools/setup-wsl.sh" >&2; exit 1; }
[ -f "$disc/sys/main.dol" ] || { echo "$disc bukan folder disc hasil ekstrak (tidak ada sys/main.dol)" >&2; exit 1; }
disc=$(cd "$disc" && pwd)

echo "== verifikasi disc"
read -r game_id revision region title < <(python3 "$tools/wiinx-read-boot" "$disc/sys/boot.bin")
[ "$game_id" = "$GAME_ID" ] || { echo "ini bukan Sengoku Basara 3 Utage ($GAME_ID), tapi $game_id" >&2; exit 1; }
sha=$(sha256sum "$disc/sys/main.dol" | cut -d' ' -f1)
[ "$sha" = "$DOL_SHA256" ] || { echo "main.dol berbeda dari yang diuji ($sha)" >&2; exit 1; }
echo "   $game_id rev $revision ($region), main.dol cocok"

echo "== proyek di $game"
mkdir -p "$game/native" "$game/lean"
# Hanya file yang isinya berubah: menyalin ulang file yang sama memperbarui
# mtime dan memicu kompilasi/link ulang yang tidak perlu.
sync_file() {
    if ! cmp -s "$1" "$2"; then cp "$1" "$2"; echo "   diperbarui: ${2#$game/}"; fi
}
for f in recomp.yml game.toml bindings.json globals.json README.md .gitignore; do
    sync_file "$template/$f" "$game/$f"
done
# Nama pembuat/versi dan ikon NRO (patch 0003 libdol-nx membaca keduanya);
# icon.jpg dibuat tools/make-assets.py dari cover-art.webp dan tidak di-commit.
# make-assets juga membuat gambar menu/splash dan tabelnya (native/basara3_assets.cpp).
python3 "$here/make-assets.py" "$repo" "$game"
for f in nro.ini icon.jpg link_libraries.txt; do
    if [ -f "$template/$f" ]; then
        sync_file "$template/$f" "$game/$f"
    else
        rm -f "$game/$f"
    fi
done
for f in "$template"/native/*.cpp "$template"/native/*.inc; do
    [ -f "$f" ] || continue
    sync_file "$f" "$game/native/$(basename "$f")"
done
for f in "$template"/lean/*.h "$template"/lean/*.inc; do
    sync_file "$f" "$game/lean/$(basename "$f")"
done
[ "$(readlink "$game/disc" 2>/dev/null)" = "$disc" ] || ln -sfn "$disc" "$game/disc"

if [ ! -f "$game/functions.map" ]; then
    echo "== peta fungsi (wiinx-refresh-map)"
    python3 "$tools/wiinx-refresh-map" "$game"
fi

# Awal fungsi yang tidak ditemukan scanner (functions.extra.map, docs/STATUS.md).
python3 - "$game/functions.map" "$template/functions.extra.map" <<'EOF'
import sys
path, extra = sys.argv[1], sys.argv[2]
lines = open(path).read().splitlines()
known = {l.split()[0].lower() for l in lines if l.strip() and not l.startswith("#")}
new = [l.strip() for l in open(extra) if l.strip() and not l.startswith("#")]
new = [l for l in new if l.split()[0].lower() not in known]
if new:
    with open(path, "w") as out:
        out.write("\n".join(sorted(lines + new)) + "\n")
    print(f"   functions.map: {len(new)} awal fungsi ditambahkan")
EOF

if [ "$rescan" = 1 ] || [ ! -s "$game/bindings.json" ]; then
    echo "== pindai native"
    "$tools/wiinx-scan" scan "$game/disc/sys/main.dol" --out "$game/bindings.json" >"$game/scan.txt"
    python3 "$tools/wiinx-find-globals" "$game" --bind --out "$game/globals.json" || true
fi
# Binding yang dicari dan diverifikasi manual (bindings.manual.json): fungsi init
# OS yang menyentuh register hardware tak-teremulasi tapi tidak dikenali
# signature scanner (docs/STATUS.md). `null` mencabut binding scanner.
python3 - "$game/bindings.json" "$template/bindings.manual.json" <<'EOF'
import json, os, sys
path, manual_path = sys.argv[1], sys.argv[2]
bindings = json.load(open(path))
changed = False
if os.path.exists(manual_path):
    for name, address in json.load(open(manual_path)).items():
        if address is None:
            if bindings.pop(name, None) is not None:
                changed = True
                print(f"   binding dicabut: {name}")
            continue
        taken = [k for k, v in bindings.items() if v.upper() == address.upper() and k != name]
        for k in taken:
            del bindings[k]
            print(f"   {address}: {k} diganti {name}")
        if bindings.get(name) != address:
            bindings[name] = address
            changed = True
            print(f"   binding manual: {name} -> {address}")
if changed:
    with open(path, "w") as out:
        json.dump(bindings, out, indent=1, sort_keys=True)
        out.write("\n")
EOF
# The merged table is the project's effective one: keep the tracked copy equal
# to it, so the next sync does not put the old table back.
cmp -s "$game/bindings.json" "$template/bindings.json" || cp "$game/bindings.json" "$template/bindings.json"

if [ "$translate" = 1 ]; then
    echo "== terjemahkan PowerPC -> C++"
    # wiinx-translate membatasi heap .NET ke HEAP_MB (bawaan 1536 MB) bila
    # thread <= 2. Kode game ini 8,2 MB: dengan batas itu translator berhenti
    # dengan OutOfMemoryException di fase "canonical decode" (build 1, dua
    # kali), walau WSL masih punya ~7 GB. 5 GB cukup; watchdog wiinx-translate
    # tetap menghentikannya kalau RAM bebas WSL di bawah 600 MB.
    # (NU1903: YamlDotNet 15.1.2 punya celah keamanan yang diumumkan; toolkit
    # menjadikan peringatannya error. Di sini ia hanya membaca recomp.yml kita
    # sendiri: tetap diperingatkan, build tidak berhenti)
    export WarningsNotAsErrors=${WarningsNotAsErrors:-NU1903}
    HEAP_MB=${HEAP_MB:-5120} "$tools/wiinx-translate" "$game" --threads "$tthreads"
else
    tmp=$(mktemp)
    "$tools/wiinx-make-globals" "$game/globals.json" "$tmp"
    if ! cmp -s "$tmp" "$game/native/guest_globals.cpp"; then
        cp "$tmp" "$game/native/guest_globals.cpp"
        echo "   diperbarui: native/guest_globals.cpp"
    fi
    rm -f "$tmp"
fi

# Kode terjemahan ditulis ulang ke bentuk akses memori yang lebih ramping
# (switch/basara3-nx/lean/guest_lean.h menjelaskan apa dan kenapa).
echo "== rampingkan kode terjemahan"
python3 "$here/lean-shards.py" "$game/generated/build_shards/base_common" "$game/lean_orig" --jobs 6
[ "$build" = 1 ] || exit 0

echo "== build NRO"
# Kode terjemahan: -O2 lebih kecil dari -O3 dengan jumlah panggilan yang sama,
# game ini tidak memasang kait per panggilan (WIINX_NO_CALL_HOOK, patch 0011)
# dan tidak pernah melihat tanda/isi NaN (WIINX_HOST_NAN, patch 0012).
shard_flags="-O2 -g0 -DWIINX_NO_CALL_HOOK -DWIINX_HOST_NAN -fno-caller-saves -freorder-blocks-algorithm=simple"
# PGO: profil dari permainan di PC memberi tahu compiler bagian mana yang sering
# jalan (dikumpulkan berdekatan, cabangnya lurus) dan mana yang tidak. Langkahnya:
#   1. build-basara3.sh ... --profile-build        (NRO ini hanya untuk PC)
#   2. mainkan di tools/tests/pc-run, tulis profil dengan `profile <DIR>` ke
#      ~/nx/basara3-nx/profile (nama berkas .gcda = objek shard)
#   3. build biasa: profil dipakai bila folder itu berisi
# Fungsi yang tidak pernah jalan saat latihan dikompilasi seperti tanpa profil.
profile="$game/profile"
if [ "$profile_build" = 1 ]; then
    shard_flags="$shard_flags -fprofile-generate=$profile -fprofile-update=single -fno-profile-values"
    stage=
elif [ -n "$(ls "$profile" 2>/dev/null | head -1)" ]; then
    echo "   memakai profil: $(ls "$profile" | wc -l) berkas"
    # Tanpa ringkasan di berkasnya, GCC mengabaikan profil diam-diam (build 20-31).
    python3 "$here/profile-summary.py" "$profile"
    # -fprofile-correction: hitungan dari beberapa thread tidak selalu pas.
    shard_flags="$shard_flags -fprofile-use=$profile -fprofile-partial-training -fprofile-correction -Wno-missing-profile -Wno-coverage-mismatch"
    # Tata letak menurut profil (bukan "simple"), cabang yang tak pernah jalan ke
    # .text.unlikely: cache instruksi Cortex-A57 hanya 48 KB.
    shard_flags="${shard_flags/-freorder-blocks-algorithm=simple/-freorder-blocks-algorithm=stc} -freorder-blocks-and-partition"
    shard_flags="$shard_flags -fno-unroll-loops -fno-peel-loops -fno-tracer -fno-split-loops -fno-unswitch-loops -fno-tree-vectorize"
fi
WIINX_SHARD_FLAGS=${WIINX_SHARD_FLAGS:-$shard_flags} \
    "$tools/wiinx-build" "$game" --skip-translate --jobs "$jobs"
nro=$game/build/basara3-nx.nro
[ -f "$nro" ] || { echo "tidak ada NRO" >&2; exit 1; }
if [ "$profile_build" != 1 ] && [ -n "$(ls "$profile" 2>/dev/null | head -1)" ]; then
    # Bukti profilnya terpakai: fungsi panas mendapat section sendiri.
    hot=$("$DEVKITPRO/devkitA64/bin/aarch64-none-elf-objdump" -h "$game/build/libdol-nx-build/libmkw_base_shared.a" | grep -c '\.text\.hot' || true)
    echo "   PGO: $hot fungsi panas dikumpulkan"
    [ "$hot" -gt 0 ] || { echo "profil tidak terpakai oleh compiler" >&2; exit 1; }
fi

if [ -n "$stage" ]; then
    # Satu folder untuk semuanya (switch_layout.h, patch 0005):
    #   sdmc:/switch/basara3-nx/{basara3-nx.nro, disc/, system/, ...}
    out=$stage/switch/basara3-nx
    mkdir -p "$out/system/bootstrap"
    cp "$nro" "$out/"
    cp "$NX_ROOT/libdol-nx/data/dsp/dsp_coef.bin" "$out/system/dsp_coef.bin"
    # First-run files for a new NAND (Dolphin's shared2/wc24 set). Without them
    # the runtime stops at "Unable to initialize managed NAND: no bootstrap
    # payload found".
    cp -r "$NX_ROOT/libdol-nx/data/wii/shared2" "$out/system/bootstrap/"
    [ -f "$template/config.toml" ] && cp "$template/config.toml" "$out/"
    [ -f "$template/splash.rgba" ] && cp "$template/splash.rgba" "$out/"
    echo "== kartu SD disusun di $stage (salin folder switch ke root kartu SD)"
    if [ -f "$out/disc/sys/main.dol" ]; then
        echo "   disc/ sudah ada di sana (atau junction ke $disc)"
    else
        echo "   salin juga folder disc: $disc -> sdmc:/switch/basara3-nx/disc/"
    fi
    [ -f "$out/update.ini" ] || cp "$template/update.ini.example" "$out/"
fi

if [ -n "$recomp" ]; then
    # A readable copy of the translated C++ (derived from Capcom's code: never
    # committed or shared).
    echo "== salinan kode hasil terjemahan -> $recomp"
    mkdir -p "$recomp"
    cp -ru "$game/generated/." "$recomp/"
    cp "$game/functions.map" "$game/bindings.json" "$recomp/"
fi
echo
echo "$nro"
