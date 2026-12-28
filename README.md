# basara-3-nx

Port *Sengoku Basara 3 Utage* (Wii, `S3HJ08`) ke Nintendo Switch lewat
**static recompilation**: kode PowerPC dari `main.dol` diterjemahkan ke C++
sekali, lalu dikompilasi ke ARM64 bersama runtime
[libdol-nx](https://github.com/nx-mod/libdol-nx) dan
[libwii-nx](https://github.com/nx-mod/libwii-nx) (renderer GX native di atas
**deko3d**) menjadi homebrew `.nro`. Bukan emulator.

Toolkit, patch, dan alur kerjanya sama dengan port yang sudah stabil
[basara-2-nx](https://github.com/aryajf/basara-2-nx) (Sengoku Basara 2 Heroes):
toolkit nx-mod dengan patch `patches/libdol-nx/0001`–`0005` dari proyek itu.

> Repo ini hanya berisi skrip, konfigurasi, dan patch. Disc, file hasil
> ekstrak, kode C++ hasil terjemahan, dan `.nro` adalah turunan game milik
> Capcom: semuanya dibuat dari disc milik sendiri dan **tidak boleh** di-commit
> atau dibagikan.

Rencana kerja: [PLAN.md](PLAN.md). Status terkini: [docs/STATUS.md](docs/STATUS.md).
Fakta disc dan executable: [docs/FACTS.md](docs/FACTS.md).

## Kebutuhan

- Windows 10/11 dengan WSL2 (Ubuntu).
- Di WSL: devkitPro (`switch-dev`, `deko3d`, `switch-mesa`,
  `switch-libdrm_nouveau`, `uam`), .NET 8, toolkit nx-mod di `~/nx/`
  (sudah terpasang di PC ini dari basara-2-nx; untuk mesin baru:
  `tools/setup-wsl.sh`).
- Ruang disk: ±3,5 GB untuk disc hasil ekstrak, ±6 GB di WSL untuk kode hasil
  terjemahan dan object file.
- RAM: ±1 GB per job kompilasi shard (`--jobs 4` bawaan, WSL 7,6 GB).
- Untuk bermain: Switch dengan custom firmware (Atmosphère) + homebrew menu.

## Langkah build

1. **Ekstrak disc** (Windows, PowerShell). Pembaca disc libdol-nx belum bisa
   mendekripsi partisi Wii, jadi bagian ini memakai DolphinTool (diambil dari
   `..\basara-2-nx\output\dolphin` kalau ada, atau diunduh):

   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\extract-disc.ps1 `
       -Iso "Sengoku Basara 3 Utage.iso" -Out output
   ```

2. **Toolkit** (WSL, sekali saja; lewati di PC ini). Memasang paket, .NET 8,
   toolkit nx-mod pada commit yang dipin, patch dari `patches/`, dan UAM:

   ```sh
   tools/setup-wsl.sh
   ```

3. **Terjemahkan dan build** (WSL, dari root repo):

   ```sh
   tools/build-basara3.sh output/disc --stage output --recomp output/recomp
   ```

   Langkahnya: verifikasi `main.dol` (SHA-256), salin proyek
   `switch/basara3-nx/` ke `~/nx/basara3-nx`, buat peta fungsi (33.769 titik
   awal), gabungkan binding manual, terjemahkan ke C++, kompilasi shard +
   runtime menjadi `~/nx/basara3-nx/build/basara3-nx.nro`, lalu susun folder
   kartu SD di `output/switch/basara3-nx/` dan salinan C++ hasil terjemahan di
   `output/recomp/`. Build ulang tanpa terjemahan: tambahkan `--skip-translate`.

   Dari PowerShell:

   ```powershell
   wsl -d Ubuntu --exec bash -c 'cd /mnt/c/Users/Administrator/Downloads/basara-3-nx && tools/build-basara3.sh output/disc --stage output --recomp output/recomp'
   ```

4. **Folder disc di staging** (Windows, sekali): junction supaya disc tidak
   tersalin dua kali di PC.

   ```powershell
   cmd /c mklink /J output\switch\basara3-nx\disc output\disc
   ```

5. **Salin ke kartu SD**: salin folder `output\switch` ke root kartu SD
   (Explorer menyalin isi junction `disc`, ±3,5 GB). Hasilnya:

   ```
   sdmc:/switch/basara3-nx/
   ├── basara3-nx.nro                 (yang dijalankan dari homebrew menu)
   ├── disc/                          (sys\ dan files\ dari disc sendiri)
   └── system/                        (Wii yang diemulasikan)
       ├── dsp_coef.bin               (ROM koefisien DSP, dari Dolphin, GPL)
       └── bootstrap/shared2/wc24/    (file awal NAND baru, dari Dolphin; WAJIB)
   ```

   Saat berjalan, runtime menambahkan `system/nand/` (save), `system/config/`,
   `logs/` dan `cache/` di folder yang sama.

6. **Jalankan** dari homebrew menu lewat *title override* (tahan R saat
   membuka sebuah game), bukan applet mode, supaya memori cukup.

## Menu awal, splash, dan pengaturan

Saat dibuka, port menampilkan menunya sendiri dengan musik: **Start game**,
**Settings**, **Update game**, **Exit** (tombol atau layar sentuh).

- **Settings** terbagi dalam tab, pindah dengan **L/R** (atau ZL/ZR), dan disimpan
  di `sdmc:/switch/basara3-nx/settings.ini`:
  - **Game**: penghitung FPS, musik menu.
  - **Graphics**: resolusi dinamis, resolusi handheld (720p/630p/540p/480p) dan
    docked (1080p/900p/720p/540p).
  - **Controllers**: getaran dan kekuatannya (25/50/75/100%), arah kamera.
  - **Cheats** (semuanya mati di awal): nyawa tidak berkurang, gauge Basara penuh,
    Sengoku Drive penuh, sekali pukul kalah, uang x10. Hanya untuk pemain. Uang
    ikut tersimpan di save, jadi cadangkan save dulu bila ragu.
  - **Languages**: English (bawaan), Indonesia, 日本語, Русский. Hanya untuk layar
    milik port; game-nya sendiri tetap berbahasa Jepang.

  Clock Switch tidak diubah oleh port; atur lewat sys-clk atau Horizon-OC.
- **Di dalam game, tekan + dan − bersamaan** untuk membuka menu port dengan tab
  yang sama. Atas/bawah memilih, kiri/kanan atau A mengubah, B atau + dan − lagi
  menutup. Perubahan langsung terlihat dan tersimpan saat menu ditutup. Game tetap
  berjalan di belakang menu, tanpa tombol.
- **Start game** menampilkan splash dengan bar muat sampai layar tali Wii Remote
  lewat (A untuk layar itu ditekan otomatis). Pesan save sesudahnya tampil
  seperti biasa dan dijawab sendiri oleh pemain.
- Gambar dan musiknya dibuat saat build (`tools/make-assets.py`) dari
  `main-menu.webp`, `main-menu.mp3`, `splashscreen.jpg` (splash) dan
  `cover-art.webp` (ikon) di root repo (tidak di-commit). Tanpa file itu, game langsung mulai tanpa menu.

## Sinkron Data dengan Sengoku BASARA 3

Menu **Sinkron Data** di game menyalin kemajuan (level, senjata, koleksi) dari
simpanan **Sengoku BASARA 3** versi Jepang (`SB3J`), game yang berbeda dari
Utage. Di Wii, tanpa simpanan itu sinkronisasinya gagal. Port membuat sendiri
simpanan **kosong** (ditulis oleh serializer game saat pertama dibuka), jadi
sinkronisasi tidak gagal lagi, tetapi tidak ada kemajuan yang bertambah.

Kalau punya simpanan asli (dari Wii atau Dolphin sendiri), ganti file ini:

`sdmc:/switch/basara3-nx/system/nand/title/00010000/5342334a/data/share/savedata.bin`

File yang sudah ada tidak pernah ditimpa oleh port. File `data.bin` hasil
ekspor Wii masih terenkripsi dan harus diekstrak dulu.

## Mengirim hasil uji

Setelah mencoba, salin `sdmc:/switch/basara3-nx/logs/` ke
`testing_logs/runN/` di repo ini (N = nomor uji) dan ceritakan sampai mana
game berjalan (layar status, layar hitam, logo Capcom, menu, crash). Log
paling penting: `boot.log`, `console.log`, `heap.log`, dan folder crash per
run. Laporan crash Atmosphère ada di `sdmc:/atmosphere/crash_reports/`.

Untuk log langsung lewat Wi-Fi: tulis IP PC ke
`sdmc:/switch/basara3-nx/system/config/loghost.txt` lalu jalankan
`tools\listen-log.ps1` di PC.

**Hindari membuka HOME Menu Wii** di dalam game untuk sekarang: menu itu
modul `hbm.rso` yang belum ikut diterjemahkan.

## Isi repo

| Path | Isi |
|---|---|
| `switch/basara3-nx/` | proyek game untuk toolkit nx-mod (recomp.yml, bindings, native) |
| `tools/extract-disc.ps1` | verifikasi + ekstrak disc dengan DolphinTool |
| `tools/build-basara3.sh` | disc → C++ → `.nro` (+ `--stage` folder kartu SD, `--recomp` salinan C++) |
| `tools/setup-wsl.sh`, `tools/build-uam.sh` | lingkungan build (dari basara-2-nx) |
| `tools/listen-log.ps1` | penerima log UDP dari Switch |
| `tools/make-assets.py` | gambar menu/splash, huruf, dan ikon NRO (dipanggil build) |
| `tools/publish-release.ps1` | terbitkan NRO sebagai release (repo public) |
| `tools/analysis/` | alat analisis DOL (`mmioscan.py`, `fninfo.py`, `xref.py`), dump thread, profil |
| `patches/libdol-nx/` | patch toolkit dari basara-2-nx (sudah terpasang di `~/nx/libdol-nx`) |
| `docs/` | fakta game dan status |
| `testing_logs/` | log build/scan dan log uji dari Switch (tidak di-commit) |
| `output/` | disc hasil ekstrak, staging kartu SD, salinan C++ (tidak di-commit) |

## Lisensi

Skrip, konfigurasi, dan patch di repo ini: GPL-3.0-or-later, mengikuti
toolkit nx-mod. *Sengoku Basara 3 Utage* © Capcom.
