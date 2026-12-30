# Status port basara3-nx

Terakhir diperbarui: 24 Desember 2026.

## Ringkasan

| Fase | Status |
|---|---|
| 0. Lingkungan | **Selesai.** Toolkit nx-mod + patch basara-2-nx di WSL (`~/nx`), DolphinTool 2609 |
| 1. Pengenalan disc | **Selesai** (sisa: fps asli, controller). Lihat [FACTS.md](FACTS.md) |
| 2. Spike kelayakan | **Selesai.** Uji 12: menu, pilih karakter, persiapan dan gameplay tampil dan bisa dimainkan |
| 3–4. Title screen, gameplay | **Berjalan.** Belum ada stage yang dilaporkan selesai; audio belum dinilai |
| 5. Performa | **Berjalan.** Uji 12: menu utama ±36 fps, pilih karakter ±22 fps, gameplay ±18 fps. Uji 13: judul 60 fps, menu 48-60, gameplay 13-31 fps; thread game yang membatasi. Uji 14: menu 55-60 fps; pertempuran 57-58 fps di clock tinggi, 17-37 fps di clock bawaan. Build 15 (v0.1.0) menunggu uji 15 |
| 6 | Belum |

## Fase 1–2: yang sudah dikerjakan

- Disc diverifikasi (`testing_logs/extract-disc.log`): hanya masalah Low (image
  rebuild/fakesigned), lalu diekstrak ke `output/disc` (3,4 GB, 19.580 file).
- `wiinx-new-game` → `~/nx/basara3-nx`; konfigurasi yang di-commit ada di
  `switch/basara3-nx/`.
- `wiinx-refresh-map`: 33.769 titik awal fungsi, 1.424 bernama.
- `wiinx-scan scan` + `wiinx-find-globals --bind`: 323 binding, 60 global
  (`testing_logs/scan-signatures.txt`, `scan-bindings.log`).
- `wiinx-scan os-globals`: layout scheduler di `SelectThread` `0x805C295C`
  → `native/basara3_game.cpp`.
- `mmioscan.py` (`testing_logs/mmioscan.txt`) + `fninfo.py`: 3 binding manual
  (`__OSInterruptInit`, `__OSInitMemoryProtection`, `OSExceptionInit`), dicocokkan
  dengan fungsi yang sama di basara2-nx. Ini mencegah crash "MMIO write blocked"
  yang dialami Basara 2 di uji ketiga.

## Build 1

Isi: proyek hasil `wiinx-new-game` + peta fungsi + binding (scanner, global,
manual) + layout OS + diagnosa heap (`basara3_heapcheck.cpp`). Belum ada menu
port, splash, atau native khusus game.

- Percobaan pertama (`testing_logs/build1.log`): translator .NET berhenti dengan
  **OutOfMemoryException** setelah leaf inlining (61.195 situs panggil, 522.940
  instruksi guest diduplikasi) dengan 2 thread translator. Di saat yang sama
  build lain (`~/kabuto-build`) berjalan di WSL dan memakai ±2,5 GB.
- Percobaan kedua (`testing_logs/build1b.log`, 2 thread, WSL sepi, ±7 GB
  tersedia): **OutOfMemoryException lagi** di titik yang sama, setelah 88 detik.
- **Penyebab sebenarnya:** `wiinx-translate` memasang `DOTNET_GCHeapHardLimit`
  = `HEAP_MB` (bawaan **1.536 MB**, dibuat untuk host kecil seperti Android)
  setiap kali `--threads` ≤ 2. Basara 2 muat di bawah batas itu; Basara 3 (kode
  2x lebih besar, 523 ribu instruksi hasil inlining) tidak. Bukan RAM WSL, bukan
  jumlah thread.
- Perbaikan: `tools/build-basara3.sh` menjalankan translator dengan
  `HEAP_MB=5120` (bisa ditimpa dari lingkungan). Toolkit bersama tidak diubah.
- Percobaan ketiga: `testing_logs/build1c.log`.

Catatan translator:

- 2 entri peta dilewati karena bukan kode: `0x80004744` (string "Metr..." dari
  "Metrowerks Target Resident Kernel" di `.init`, sama seperti `memset` palsu di
  Basara 2) dan `0x800066FC` (data).
- Panggilan ke `0x00000060` dari `0x805B96B0` ada di dalam `OSExceptionInit`,
  yang diganti native, jadi tidak pernah dijalankan.

## Build 2 (22 Desember 2026, PC ThinkPad) — NRO jadi

PC baru (ThinkPad X13 G2, i7-1165G7, 16 GB). WSL dipasang dari nol: Ubuntu
24.04 di `D:\WSL\Ubuntu`, RAM 12 GB + swap 8 GB (`%USERPROFILE%\.wslconfig`),
user `arya` (`tools/install-wsl.ps1`, lalu `tools/setup-wsl.sh`).

- `apt.devkitpro.org` / `pkg.devkitpro.org` menolak koneksi ini (403
  Cloudflare). `/opt/devkitpro` disalin dari image resmi
  `devkitpro/devkita64` di Docker Hub (`sha256:1fc388c3…0282`, dengan
  `skopeo` + `umoci`): GCC 15.2.0 (PC lama: 16.1.0), libnx 4.12.0,
  deko3d 0.5.0.
- Translator gagal dikompilasi: peringatan audit NuGet NU1903 (YamlDotNet
  15.1.2) menjadi error. `build-basara3.sh` sekarang menyetel
  `NuGetAudit=false`.
- Terjemahan dan seluruh kompilasi lolos dengan `--jobs 6` (±104 menit), tanpa
  OOM; swap praktis tidak terpakai (`testing_logs/build2.log`).
- Link gagal (`undefined reference to uncompress`): patch 0005 mengharapkan
  proyek game punya `link_libraries.txt`. Ditambahkan (`z`), build ulang
  `--skip-translate` ±1,5 menit (`testing_logs/build2b.log`).
- Hasil: `output/switch/basara3-nx/basara3-nx.nro` (314 MB), `system/`, junction
  `disc`; salinan C++ di `output/recomp/`. Diuji di uji 1.

## Uji 1 (22 Desember 2026, build 2): berhenti di OSInit

Gejala: splash WII NX, layar hitam, lalu tertutup sendiri (±18 detik). Log di
`testing_logs/run1/`. Runtime, NAND, disc dan renderer siap (2,6 detik), kode
game mulai berjalan, lalu `OSFatal` dari `OSInit` (`0x805B8F00`, LR
`0x805B934C`) dengan pesan kosong. Frame yang ditampilkan: 0.

1. **Versi IOS.** SDK Agustus 2010 membandingkan IOS yang berjalan
   (`0x80003140` = `0x0038161E`) dengan yang diminta disc (`0x80003188`).
   Runtime tidak mengisi `0x80003188` (0) → "This firmware is an improper
   version for this SDK" → `OSFatal`.
2. **Arena MEM1 menimpa stack.** Toolkit menganggap stack 64 KB setelah `.bss`
   (arena `0x809D25E0`); stack game ini 192 KB (`r1` awal `0x809F25D0`).
   `ClearArena` menghapus stack yang sedang dipakai: `r30`/`r31` dan alamat
   kembali `OSInit` menjadi 0 (karena itu pesan fatalnya kosong). Arena yang
   benar: `0x809F25E0`.
3. Teks konsol game (OSReport/OSPanic) dibuang oleh native `ConsoleWrite`.

## Build 3 (22 Desember 2026)

- `native/basara3_boot.cpp`: mengisi `0x80003188` dan membetulkan awal arena
  (`WiinxAfterDataSections`); mencatat teks konsol game sebagai `[guest] ...`
  di `console.log` (dibatasi 256 KB).
- Patch toolkit `0006-guest-console-write-hook.patch`: hook weak
  `WiinxGuestConsoleWrite`; tanpa hook, perilaku toolkit tidak berubah.
- Tanpa terjemahan ulang (`testing_logs/build3.log`, 2,5 menit). Diuji di uji 2.

## Uji 2 (22 Desember 2026, build 3): 4 frame, lalu macet

Gejala: penghitung 0 fps / 0 ms, layar tidak bergerak. Log di
`testing_logs/run2/`. Kedua perbaikan build 3 terbukti: `OSInit` selesai, arena
MEM1 `0x809F25E0`. SC, NAND, DVD (19.925 entri FST), G3D, GX, KPAD dan AX
menyala, alokator MT Framework dibuat, 3 pembacaan disc, 4 present.

Thread utama lalu berputar di `0x8071B540` (present renderer `0x8071B3A4`):
sesudah `VIWaitForRetrace` flag flip (renderer + `0x22280`) dibaca **sekali**,
lalu diulang tanpa dibaca lagi. Flag itu dihapus callback pre-retrace
`0x8071B79C`. Toolkit melewati penantian kalau frame terlambat ≥ 2 retrace
(`[viwait] late frame, wait skipped (#1)`), jadi callback belum jalan dan flag
masih 1. Di dump, flag sudah 0 tetapi `r0` masih 1. Hanya ada satu loop seperti
ini di kode game (dua lainnya di rutin berhenti SDK, `0x805C0924`/`0x805C096C`).

Tidak menghalangi, untuk dicek nanti: font ROM sistem dijawab nol (tidak ada
`system/ipl.bin`), ES tidak punya tiket judul (-106), `play_rec.dat` tidak ada.

## Build 4 (22 Desember 2026)

- Patch toolkit `0007-vi-must-wait-hook.patch`: hook weak `WiinxViMustWait`;
  selama bernilai true, `VIWaitForRetrace` tidak dilewati dan baru kembali
  sesudah bernilai false. Tanpa hook, perilaku toolkit tidak berubah.
- `native/basara3_vi.cpp`: mengembalikan flag flip renderer.
- Konsekuensi: frame yang terlambat menunggu retrace berikutnya, seperti di Wii
  (bahan Fase 5 kalau fps rendah).
- `testing_logs/build4.log`, 1,5 menit. Terbukti di uji 3.
- Diketahui: `setup-wsl.sh` tidak bisa dijalankan ulang di pohon toolkit yang
  sudah dipatch (cek balik 0002–0004 gagal karena tertimpa patch sesudahnya);
  pemasangan baru dari nol tidak terpengaruh.

## Uji 3 (22 Desember 2026, build 4): game berjalan, save gagal

Gejala: game berjalan, tetapi menyimpan memunculkan pesan kesalahan. Log di
`testing_logs/run3/`: ±57 detik, 60 present/detik di menu, tidak ada laporan
crash Atmosphère. Pesan itu kemungkinan besar layar error milik game sendiri
(belum ada foto layarnya).

Di detik 7,8–9,1 dan 32–33,9, ISFS menjawab -106 (tidak ada) untuk `/tmp`,
`/title/00010004/5333484a/data` dan subfoldernya, termasuk `GetUsage` untuk
`/tmp`. Di Wii, IOS menyediakan `/tmp` kosong setiap boot dan ES membuat folder
data judul saat disc dijalankan; NAND di kartu SD tidak punya keduanya. Cek
ruang kosong game (`0x807ED948`: `/tmp` dan folder data) gagal, dan log tidak
memuat satu pun percobaan membuat file yang gagal. Kesimpulan (belum terbukti di
Switch): game berhenti sebelum membuat file save.

`[audio] ... peak=0` di seluruh uji 3 dan 4 bukan bukti bug: di dump uji 4 semua
96 voice AX belum pernah dipakai, dan ucode DSP-nya (`4cc52064`) dikenal toolkit.
Game belum memutar suara sebelum video pembuka.

## Build 5 (22 Desember 2026)

- `native/basara3_nand.cpp`: sebelum kode game berjalan, membuat dan
  mengosongkan `/tmp` serta membuat folder data judul (isinya tidak disentuh).
  Logikanya diuji di host: folder dibuat, `/tmp` kosong, save lama tetap ada.
- Trace NAND (`debug.nand_trace`) menyala secara bawaan supaya uji 4 mencatat
  semua permintaan save. **Matikan lagi setelah save terbukti jalan**: setiap
  baris menulis ke kartu SD.
- Toolkit tidak diubah; tanpa terjemahan ulang (`testing_logs/build5.log`,
  2,5 menit). Diuji di uji 4.

## Uji 4 (22 Desember 2026, build 5): save terbentuk, berhenti di video pembuka

Gejala: force close. Log di `testing_logs/run4/`.

- **Save terbentuk.** Semua langkah (`/tmp/sys_tmp/save_h.bin` dan `banner.bin`
  dibuat, lalu dipindah ke folder data) menjawab 0, dan file
  `share/save_h.bin` (81.920 byte) serta `banner.bin` ada di kartu SD. Membaca
  save saat game dibuka lagi belum diuji.
- **Berhenti di detik ±46**, tepat setelah pustaka video Mobiclip menyala
  (`RVL_MWM - ACTIMAGINE_MO`): lompatan tidak langsung dari `0x807FCCE8` ke
  `0x80812EE0`, yang tidak diterjemahkan (`crash_missing_target.txt`).
- Penyebab: peta fungsi. Pemindai mengenali awal fungsi dari prolog, `bl` dan
  pointer di data; rutin blok Mobiclip adalah fungsi daun yang alamatnya
  dimasukkan ke tabel saat runtime. `0x80812EE0` tercatat keliru sebagai
  `0x80812EF4` (letak `stwu`-nya).

## Build 6 (22 Desember 2026)

- `switch/basara3-nx/functions.extra.map`: 49 awal fungsi di `0x807F7000`–
  `0x8081C000`, digabung `build-basara3.sh` ke `functions.map`. Dicari dari kode
  sesudah `blr`/padding yang tidak terdaftar, lalu dicocokkan dengan dump memori
  uji 4: semua pointer Mobiclip di dump yang belum terdaftar ada di daftar ini.
- Terjemahan ulang penuh (`testing_logs/build6.log`). Belum diuji di Switch.

## Cara uji di Switch

1. Salin folder `output\switch` ke root kartu SD (lihat README langkah 4–5).
2. Jalankan `basara3-nx` lewat *title override* (tahan R saat membuka game).
3. Catat sampai mana: layar status runtime, layar hitam, logo Capcom, menu, crash.
4. Salin `sdmc:/switch/basara3-nx/logs/` ke `testing_logs/run1/`, plus laporan
   crash Atmosphère (`sdmc:/atmosphere/crash_reports/`) kalau ada.

Yang paling mungkin muncul di uji pertama (dari pengalaman Basara 2): fungsi
SDK lain yang menyentuh register tak-teremulasi, macet di frame pacing MT
Framework (breakpoint FIFO GX / token draw-sync), dan pembacaan file `.arc`.

## Risiko yang sudah terlihat

- `hbm.rso` (HOME Menu Wii) belum diterjemahkan: jangan buka HOME Menu Wii.
- `GXSetDrawSync`, `GXEnableBreakPt`/`GXDisableBreakPt` tidak ditemukan scanner.
- API `NAND::*` tingkat tinggi tidak ditemukan scanner: save belum pasti jalan
  (gagal di uji 3, lihat build 5).

## Uji 5 (22 Desember 2026, build 6): layar hitam

Log di `testing_logs/run5/`, ±86 detik, tanpa crash: game tetap 60 frame/detik
dengan 1 draw per frame. Aktivitas berhenti di detik ±6,9, sesudah `pause.arc`
disalin ke `/tmp` dan file berikutnya mulai dibaca dari disc (log `[dvd]` hanya
mencatat sampai pembacaan #11). Di uji 4 langkah berikutnya (`homebutton`)
muncul di detik 7,8; kali ini tidak pernah, dan pustaka Mobiclip tidak sempat
menyala, jadi perbaikan build 6 belum teruji. Belum diketahui apakah ini
terjadi setiap kali atau kadang-kadang.

## Uji 6 (22 Desember 2026, build 6): macet di "memuat" save

Log di `testing_logs/run6/`. Kali ini loading awal lolos sampai menu (jadi layar
hitam uji 5 tidak terjadi setiap kali; penyebabnya belum diketahui). Memuat save:
`banner.bin` dibaca, `ioctl 0x06` pada `share/save_h.bin` menjawab 0, lalu tidak
ada apa-apa lagi sementara game tetap menggambar. Buka/baca file NAND lewat
native tidak tercatat di log, jadi panggilan yang menggantung belum terlihat.

## Build 7 (22 Desember 2026, diagnosis)

- `patches/libwii-nx/0001-nand-trace-api-calls.patch`: dengan `debug.nand_trace`,
  panggilan API NAND native (`[nand] call ...`) dan setiap callback async ikut
  dicatat. Tanpa trace, perilaku toolkit tidak berubah. `setup-wsl.sh` sekarang
  juga menerapkan `patches/libwii-nx/`.
- `native/basara3_dump.cpp`: menyimpan MEM1 sekali di sekitar detik 60 ke
  `logs/mem1-hang.bin` (untuk `tools/analysis/threads.py`). Hapus sesudah save
  termuat.
- Tanpa terjemahan ulang (`testing_logs/build7.log`). Belum diuji.

## Uji 7 (22 Desember 2026, build 7): save termuat, video jalan, crash sesudahnya

Log di `testing_logs/run7/`.

- Save termuat (jadi macet "memuat" uji 6 tidak terulang; penyebabnya tidak
  pernah terlihat) dan video pembuka jalan lancar, dengan suara (`peak` ±12.000).
- Stik dan `+` tidak bereaksi: `KPADRead` dan `WPADProbe` game ini (SDK Agustus
  2010) tidak dikenali pemindai, jadi input tidak pernah sampai ke game.
- Sesudah video: crash `MMIO read blocked` di `0xCC005036`, dari `AIStopDMA`
  (`0x805590F0`) yang tidak punya native.

## Build 8 (22 Desember 2026)

- Binding manual: `KPADRead` `0x805AAF80`, `WPADProbe` `0x805D6F70`,
  `WPADSetConnectCallback` `0x805D7090`. KPADStatus game ini 0xF0 byte; toolkit
  mengisi 0x84 byte pertama (termasuk Classic Controller).
- `native/basara3_audio.cpp`: `AIStopDMA`.
- Trace NAND dan dump MEM1 diagnosis dicabut.
- Terjemahan ulang (`testing_logs/build8.log`). Belum diuji.

## Uji 8 (22 Desember 2026, build 8): layar memuat tidak selesai

Log di `testing_logs/run8/`.

- Stik dan `+` berfungsi, video pembuka bisa dilewati.
- Di layar memuat, frame berhenti dipresentasikan (`presents=3415`, sekitar
  detik 80–90) dan tidak bertambah lagi. Game tidak crash: thread suara
  (`0x90143380`, tidur 1 ms berulang) dan audio tetap berjalan.
- Dump memori: thread utama (`0x8097E918`) READY dengan `suspend=1`, dan tidak
  ada alarm tidur atas namanya. Siapa yang menangguhkannya belum diketahui.
- Catatan untuk analisis dump: `mem1.bin` ditulis selagi guest berjalan, jadi
  struktur yang berubah cepat (antrean alarm) bisa tampak tidak urut. Itu bukan
  bug.

## Build 9 (22 Desember 2026, diagnosis)

- `native/basara3_stall.cpp`: membungkus `OSSuspendThread` (`0x805C34B0`),
  `OSSleepThread` (`0x805C3640`), `OSResumeThread` (`0x805C3210`); binding
  scanner-nya dibuat `null`. Kalau 5 detik tidak ada frame baru, baris
  `[stall]` berisi status semua thread, rantai pemanggil terakhir, dan antrean
  alarm ditulis ke `console.log` (maksimal 3 kali). Belum memperbaiki apa pun.
  Hapus sesudah penyebabnya ketemu.

## Uji 9 (22 Desember 2026, build 9): layar hitam sesudah splash

Log di `testing_logs/run9/`. Regresi dari build diagnosis, penyebabnya ada di
uji 10.

## Build 10 (22 Desember 2026, diagnosis)

- Binding thread dikembalikan seperti build 8.
- `patches/libdol-nx/0008-thread-event-hook.patch`: hook weak `WiinxThreadEvent`
  di awal `OSSuspendThread`/`OSSleepThread`/`OSResumeThread`. Tanpa native game,
  perilaku toolkit tidak berubah.
- `native/basara3_stall.cpp` memakai hook itu (keluaran `[stall]` sama seperti
  rencana build 9). Belum diuji.

## Uji 10 (22 Desember 2026, build 10): masih layar hitam

Log di `testing_logs/run10/`. Sama persis dengan uji 9 (`presents=0`), jadi
penyebabnya bukan binding, melainkan kode yang sama di kedua build:
`basara3_stall.cpp` menelusuri rantai pemanggil thread audio (`0x80D78130`, hanya
dua frame) sampai alamat 0. `Memory::TryRead32` di alamat tak valid melempar
`AccessViolation`, dan di fiber guest itu menggantung (kenapa, belum diselidiki).
Buktinya: thread audio `state=2 suspend=0`, padahal `OSSuspendThread` sudah
dimasuki. Pelajaran: native yang jalan di fiber guest harus memeriksa rentang
alamat sendiri, jangan mengandalkan `TryRead32`.

## Build 11 (22 Desember 2026, diagnosis)

- `basara3_stall.cpp` hanya membaca alamat RAM MEM1/MEM2 yang sah. Diuji di PC
  dengan dump memori uji 10 dan alamat rusak (ASan/UBSan).
- Macet di layar memuat (uji 8) belum diperbaiki. Belum diuji di Switch.

## Uji 11 (22 Desember 2026, build 11): layar memuat tidak pernah selesai

Log di `testing_logs/run11/`. Layar hitam uji 9–10 hilang. Movie bisa dilewati
(detik 30), lalu "Memuat…" terus sampai game ditutup di detik 100.

| Detik | Yang terjadi |
|---|---|
| 31–52 | 0–3 fps. Game menyalin `.arc` dari disc ke NAND (`/tmp/nativeWii`), 256 KB sekali tulis, dan tiap tulisan menahan thread game |
| 52–61 | 60 fps, tetapi CPU guest tidak pernah menganggur |
| 61–100 | 60 fps, CPU guest menganggur, loading tidak maju |

**Penyebab loading tak berujung.** Di uji 8, watchdog mencatat `osThread=0 ctx=0`
di fase kedua padahal thread utama sedang jalan dan loader siap jalan
(`runBits=0x60018000`). Di runtime, satu-satunya yang menolkan `ctx` adalah ujung
`FiberProc` (`fiber_manager.cpp`), yaitu saat fungsi sebuah thread selesai. Ia
lalu pindah ke fiber scheduler, dan itu fiber milik thread utama game. Akibatnya:

- thread utama terbangun di tengah tidurnya, tanpa thread aktif;
- `OSLockMutex`, `OSSleepTicks`, dan `SelectThread` tidak berbuat apa-apa selama
  thread aktif 0, jadi loader tidak kebagian giliran;
- hitungan `suspend` thread utama tertinggal di 1, persis dump memori uji 8.

Pemicunya: setiap pembacaan NAND/disc asinkron (`0x807EECC0`, `0x80661DC4`)
memakai satu thread berumur pendek. Thread mana yang selesai pada saat itu tidak
bisa dilihat di dump, karena memorinya sudah dibebaskan.

Direproduksi di PC dengan kode scheduler toolkit yang asli
(`tools/tests/thread-return/run.sh`): tanpa perbaikan, tidur 50 ms berakhir di
20 ms, thread aktif 0, `suspend=1`, loader 0 dari 40 potongan. Dengan perbaikan
semuanya benar, juga sesudah 500 thread pendek berturut-turut.

## Build 12 (22 Desember 2026)

- `patches/libdol-nx/0009-thread-return-hook.patch` (hook weak
  `WiinxThreadReturned`) + `native/basara3_threadexit.cpp`: thread yang fungsinya
  selesai masuk ke `OSExitThread`, seperti di konsol. Tanpa native game, perilaku
  toolkit tidak berubah. Basara 2 memakai toolkit yang sama dan mungkin punya bug
  ini juga (belum diperiksa).
- `native/basara3_romcache.cpp`: `0x807256A0` (antrean salin ke NAND) selalu
  menjawab 0, "tidak diterima". Semua pemanggilnya lalu lanjut seperti sesudah
  penyalinan selesai, dan loader membaca berkasnya dari disc. Ini menghapus fase
  0–3 fps. Berkas yang disalin sambil ditunggu (`0x80724E74`) tetap disalin.
- `basara3_stall.cpp` dan patch 0008 dibiarkan sampai uji 12 membuktikan
  perbaikannya.
- Belum diuji di Switch.

## Uji 12 (23 Desember 2026, build 12): bisa dimainkan, tapi lambat

Log dan screenshot: `testing_logs/run12/`. Mode genggam, EFB 1280x720, ±150 detik.

- **Perbaikan layar memuat terbukti:** 0 baris `[stall]`, tidak ada crash. Menu,
  pilih karakter, persiapan, intro stage dan gameplay tampil.
- Kesalahan yang tersisa di log hanya yang wajar: ISFS -106 untuk
  `/tmp/nativeWii` dan `play_rec.dat` yang belum ada.
- **Kamera terbalik** di kedua sumbu (laporan pemain).

| Adegan | ms/frame | Penyebab |
|---|---|---|
| Layar judul | 17 | - |
| Menu utama | 27-32 | thread game (render hanya ±9 ms) |
| Pilih karakter | 45 | GPU penuh: 21-23 ms/frame render menunggu GPU, hanya ±285 GPU draw |
| Gameplay | 55 | render 48 ms (baca perintah 18, konversi vertex + draw 29) untuk ±17.000 strip; thread game ±35-42 ms |

- Beberapa detik pertama gameplay 5-7 detik per 60 frame: shader dikompilasi saat
  pertama dipakai, lalu tersimpan di `cache/shaders.pack`.
- **Kenapa optimasi Basara 2 tidak terasa:** patch 0003-0005 menyalakannya lewat
  menu port. Basara 3 belum punya menu itu, jadi semuanya mati (log: "draw thread
  drew 0 ms").
- Target fps game sendiri: 60 di stage satu pemain; 30 untuk dua pemain dan
  cutscene cerita ([FACTS.md](FACTS.md)). Cutscene 30 fps bukan masalah port.

## Build 13 (23 Desember 2026)

Patch toolkit `0010-fast-tev-strip-runs-and-settled-textures.patch` (tanpa bit opsi
di bawah, shader dan pemeriksaan tekstur sama seperti sebelumnya) dan
`native/basara3_perf.cpp`:

- **Shader TEV cepat** (opsi `0x200000`): bilangan bulat di dalam float, bukan
  aritmetika int per komponen. Kode GPU 1280 -> 768, 2560 -> 1280 dan 3328 -> 1536
  byte untuk tiga susunan umum. `tools/tests/tev-fast/run.sh`: 4.000 susunan acak
  (16,4 juta piksel), identik kecuali 197 piksel berkabut yang beda 1 dari 255.
  Shader lama ternyata meleset dari hardware: "setengah" 127,5 (seharusnya 128),
  masukan tidak dibulatkan ke 8 bit.
- **Deretan strip:** strip kedua dan seterusnya dari larik yang sama tidak dihitung
  ulang dan menyambung entri sebelumnya (`gx_deferred.hpp`). Baca perintah 137 ->
  22 ns per strip di PC. `tools/tests/strip-path/run.sh`: 12.000 aliran acak, 15,9
  juta vertex, identik.
- **Thread gambar sendiri** di core 1 (opsi `0x2000`, sudah teruji di basara2-nx).
- **Tekstur yang tidak berubah** 8 frame berturut-turut diperiksa penuh tiap 8 frame
  (opsi `0x100000`); sampelnya tetap tiap frame. Sebelumnya 4,4 MB di-hash per frame.
- **Clock dinaikkan** (dicabut di build 14) selama game berjalan: CPU 1785 MHz, GPU 460,8 MHz (genggam) /
  768 MHz (dock), memori 1600 MHz; tidak pernah menurunkan. Baterai lebih boros dan
  konsol lebih hangat. Matikan dengan file kosong
  `sdmc:/switch/basara3-nx/no_boost.txt`.
- **Resolusi menyesuaikan** hanya saat GPU yang membatasi: 100% -> 87% -> 75% -> 67%
  (genggam, minimal 480 baris), naik lagi kalau GPU longgar. Baris `[perf]
  resolution` di `boot.log`.
- **Kamera** dibalik di kedua sumbu (`WiinxPortMenuStickInvert` = 3).
- **Profiler sementara:** 10 detik sampel saat fps rendah, paling banyak 6 kali
  (`logs/pcsamples*.bin`), untuk melihat isi 35-42 ms thread game.
- Dicabut: `basara3_stall.cpp` dan patch 0008 (tugasnya selesai).

Hasil: relink 77 detik, `testing_logs/build13.log`, SHA-256 NRO `c91d26d3...e1fd` (build
= staging). ELF untuk membaca profil: `~/nx/basara3-nx/elf/build13.elf`. Ketiga uji di
`tools/tests/` lolos.

Belum terbukti di hardware. Gameplay kemungkinan membaik tapi belum tentu 60 fps:
thread game sendiri lebih lama dari 16,7 ms dan baru bisa dikejar setelah profil uji 13.

## Uji 13 (23 Desember 2026, build 13): stabil, gameplay masih lambat

Log: `testing_logs/run13/`, 258 detik, tidak ada crash, tidak ada screenshot baru.
Log berhenti tanpa baris keluar, kemungkinan ditutup lewat HOME.

| Adegan | ms per 60 frame | fps |
|---|---|---|
| Judul / diam | ±1000 | 60 |
| Menu utama | 1050-1130 | 53-57 |
| Menu lain, pilih karakter | 1250-2100 | 29-48 |
| Gameplay | 1950-4600 | 13-31 |

- **Clock:** kenaikan dari port dikembalikan ke bawaan (CPU 1020, GPU 307, memori
  1331 MHz) setiap detik oleh Horizon-OC/sys-clk. Permintaan pengguna: port tidak
  mengubah clock sama sekali; diatur lewat sys-clk/Horizon-OC.
- **Pembatasnya thread game**, bukan GPU (tunggu GPU 20-29 ms per 60 frame). Thread
  render sibuk 1000-1500 ms dan thread pipa 900-1380 ms per 60 frame.
- **Penyebab utama: kode terlalu besar.** 34.428 fungsi game menjadi 290 MB kode
  mesin dari 8,2 MB kode asli (35 kali). Profil sangat rata: 77% waktu di kode
  terjemahan tanpa satu fungsi pun yang menonjol, tanda cache instruksi yang terus
  meleset. Setiap akses memori game membawa jalur lambatnya sendiri.
- Penurun resolusi turun ke 66% karena lonjakan sesaat waktu memuat, lalu tidak
  pernah naik lagi.

## Build 14 (23 Desember 2026)

Terjemah ulang penuh. Patch toolkit `0011-slim-guest-access-and-fifo-window.patch`:

- **Akses memori ramping:** jalur cepat tetap di tempat, jalur lambat jadi satu
  panggilan ke fungsi assembly yang menjaga semua register
  (`src/cpu/guest_slow_access.cpp`). Tabel halaman disejajarkan 4 KiB supaya
  alamatnya satu instruksi.
- **Jendela pipa GX:** tulisan ke FIFO masuk langsung ke penyangga pipa, tanpa
  melewati fungsi C++ per kata.
- **Float, paired-single dan CR** ditulis lebih pendek (NEON).
- Kode terjemahan dikompilasi `-O2 -DWIINX_NO_CALL_HOOK` (`tools/build-basara3.sh`).
- **Penurun resolusi:** turun hanya setelah tiga jendela berturut-turut dibatasi GPU,
  dan bisa naik lagi.
- **Clock tidak disentuh lagi.** `no_boost.txt` tidak berpengaruh dan boleh dihapus.

Uji di PC: `tools/tests/guest-access/run.sh` (bentuk ramping dibanding bentuk lama
di AArch64 lewat qemu, 150.000 akses acak termasuk ±9.400 fault: sama; 29,2 juta
nilai float: 0 beda; kesalahan yang sengaja ditanam tertangkap). Tiga uji lama lolos.

Hasil: kode program 311 MB -> 118 MB, NRO 121 MB, build penuh 30 menit (dulu ±105).
SHA-256 NRO `fbbf28aa...5096` (build = staging), log `testing_logs/build14.log` dan
`build14b.log`, ELF `~/nx/basara3-nx/elf/build14.elf`.

- **Tekstur tidak lagi dibuang** kalau satu frame mengirim lebih dari 48 MB (memuat
  stage): ditemukan oleh uji main di PC, belum pernah terlihat di log Switch.

## Uji main di PC (23 Desember 2026, build 14)

`tools/tests/pc-run/run.sh` memuat ELF build Switch apa adanya di qemu-aarch64 dan
hanya mengganti svc, kartu SD, driver GPU, jendela, audio dan tombol. Tanpa gambar,
dan kecepatannya bukan kecepatan Switch. Aliran perintah GPU diperiksa (kepala
perintah dan alamat), tanda selesai ditulis seperti GPU.

- Jalur yang dilalui otomatis: save baru, video pembuka (dilewati), judul, menu, mode
  cerita, peta, persiapan, pertempuran `st030`, pengaturan, muat save lama.
- Dua sesi 15 menit dengan tombol acak: tidak ada crash, macet, atau perintah GPU
  rusak; memori 900-930 MB. Di sini tekstur yang terbuang ditemukan.
- Dengan perbaikannya, dua sesi lagi masing-masing 15 menit (`PCRUN_SLOW=4`, jam game
  4x lebih lambat): tidak ada crash atau macet, tekstur tidak lagi terbuang, keluar normal.
- **Batas fps terbaca dari memori game:** menu 60; pertempuran mode cerita yang diuji
  (`st030`, dua tokoh `pl028` + `pl023`, `cockpit2P.arc`) 29,97, terukur 29-30. Jadi
  30 fps di sana adalah permintaan game, bukan kekurangan port.
- Belum tercakup: stage lain, mode satu tokoh, gambar yang benar, kecepatan di Switch.

## Uji 14 (23 Desember 2026, build 14): jauh lebih lancar, pertempuran ramai masih drop

Log: `testing_logs/run14/` (dua sesi genggam, tidak ada crash, log utuh sampai akhir).

| Adegan | Sesi 1 (`boot.prev.log`) | Sesi 2 (`boot.log`) |
|---|---|---|
| Menu | 59-60 fps | 55-59 fps, sesekali 40-50 |
| Pertempuran | **57-58 fps** | **17-37 fps** |
| Cerita dua tokoh (batas game 30) | 30 fps | 25-30 fps |

- **Beda kedua sesi adalah clock CPU.** Semua pekerjaan thread game di sesi 1 selesai
  1,6-2,2x lebih cepat daripada di sesi 2, dengan build dan adegan yang sebanding: sesi 1
  berjalan di clock CPU yang lebih tinggi (cocok dengan 1785 MHz), sesi 2 di 1020 MHz
  bawaan. Clock diatur pengguna (sys-clk/Horizon-OC); port tidak menyentuhnya.
- **Yang membatasi tetap thread game.** GPU dan thread render menunggu, bukan ditunggu.
- Profil thread game di pertempuran (`pcsamples_2.bin`, sampel dari bagian yang ramai):
  75% kode terjemahan, 7% perantara panggilan fungsi, 7% native lain (terbanyak
  `PSMTXCopy`/`PSMTXIdentity`/`PSMTXConcat` lewat jalur native), 3% `snprintf` untuk
  jejak pergantian thread, 2% mutex. **Menganggur di bawah 1%**: jam retrace bukan
  penyebab, jadi tidak diubah.

## Build 15 (23 Desember 2026): kode terjemahan diramping lagi

Sesudah uji 14 (pertempuran ramai 17-37 fps di clock bawaan):

- `tools/lean-shards.py` menulis ulang kode hasil terjemahan ke bentuk pendek di
  `switch/basara3-nx/lean/guest_lean.h` (akses memori, panggilan, perbandingan dan
  CR0); `PSMTX*` memakai kode terjemahan; patch toolkit 0012 (jejak thread tidak
  diformat saat dicatat, tanpa uji jalur NaN); `-fno-caller-saves
  -freorder-blocks-algorithm=simple`.
- Fungsi terpanas menyusut jauh (contoh `805FEA20`: 40.764 -> ±14.500 byte), ELF
  266 -> 223 MB, NRO 121 -> 78 MB.
- `tools/tests/lean-shards/` (fungsi acak, bentuk lama dibanding baru): 0 fungsi beda.
- Build pertama **berhenti di awal** (ditemukan di PC, tidak pernah sampai ke
  Switch): pemeriksaan MEM1 menuntut halaman terakhir ikut jalur cepat, padahal
  toolkit sengaja mengecek halaman terakhir setiap pemetaan. Pemeriksaan diperbaiki.

## v0.1.0 (23 Desember 2026): menu awal, splash, update

- `native/basara3_frontend.cpp`: menu (Start game, Settings, Update game, Exit)
  dengan musik; splash dengan bar muat dari boot sampai video pembuka
  (kemajuan dibaca dari file yang dibuka game, `--wrap=fsFsOpenFile`); layar tali
  Wii Remote ditekan A otomatis (dibiarkan, baru lanjut sendiri setelah ±87 detik).
- `native/basara3_update.cpp`: release terbaru repo public, token dari
  `update.ini` di kartu SD, ukuran + SHA-256 + magic NRO dicek, NRO lama jadi `.bak`.
- `tools/make-assets.py`: gambar menu per pilihan, versi ditulis dari `nro.ini`,
  splash dan ikon dari `cover-art.webp`, huruf.
- Nama di homebrew menu "Sengoku Basara 3: Utage", versi 0.1.0.
- Uji PC (`tools/tests/pc-run`, kini memalsukan layar menu dan audionya): menu,
  Settings tersimpan, Exit, Update tanpa jaringan, Start -> splash -> video
  pembuka tanpa tombol apa pun. `tools/tests/frontend/` lolos.
- **Belum bisa diuji di PC:** unduhan update sungguhan (tidak ada jaringan di
  harness), tampilan splash di atas renderer, suara menu di Switch.

Rilis `v0.1.0` terbit di repo (public), NRO 88.932.164 byte, SHA-256
`01c97c09...eb72` (build = staging = GitHub), ELF `~/nx/basara3-nx/elf/v010.elf`.
Uji ketahanan 15 menit di PC (menu, splash, pertempuran): tanpa crash, macet, atau
galat GPU; di pertempuran waktu CPU thread game 75-93 ms/gambar, build 14 di
adegan serupa 100-220 ms (angka qemu, hanya perbandingan). Pembaca jawaban update
diuji dengan jawaban asli GitHub untuk rilis ini.

## Uji 15 (23 Desember 2026, v0.1.0): jalan, pertempuran masih drop

- Tanpa crash. Menu, cek update (HTTP 200), dan splash jalan di Switch
  (`[splash] done after 23929 ms`). Layar tali Wii Remote sendiri ±18 detik.
- fps: menu 55-60; pertempuran 25-45, sebagian 15-23 (kompilasi shader pertama
  kali oleh UAM; tersimpan di `cache/shaders.pack`, jadi hanya sekali).
- Frame pertempuran: ±26.000 strip / 120.000 vertex. Per frame: draw pipe ±22 ms,
  parser ±9 ms, thread game 16-26 ms (menunggu GXDrawDone 4-10 ms). GPU bukan
  pembatas. Thread game: 67% kode terjemahan, 17% menunggu renderer.
- Clock CPU run 15 tidak tercatat.

## Build 17 (24 Desember 2026): model disimpan di memori GPU

- **Kept runs** (patch 0013, `gx_kept.hpp`, opsi `0x400000`): run draw di display
  list yang sama tiga frame berturut-turut disimpan sebagai vertex yang sudah
  dikonversi + indeks di memori GPU. Setiap frame datanya dicek lagi (hash XXH3
  per blok 1 KB); kalau berubah dipakai jalur biasa. Test `tools/tests/kept-runs/`
  (±100 juta vertex, 0 salah; validasi dimatikan -> 53 dari 60 adegan gagal).
- boot.log ditulis thread terpisah setelah menit pertama (commit kartu SD menahan
  thread game setiap tombol ditekan).
- `[perf] CPU ... MHz` di boot.log: clock yang terukur (hanya membaca).
- Profiler sementara: paling banyak 3 x 10 detik, jeda 2 menit.
- Splash memakai `splashscreen.jpg`; tulisan "Tekan A" dihapus.
- PGO ditunda sampai hasil uji Switch.
- Uji PC (`pc-run`, angka qemu, hanya perbandingan), per frame:
  - adegan menu yang sama: thread render 10 -> 5 ms, thread gambar 9 -> 3 ms;
  - pertempuran 16.000-24.000 strip (adegan tidak persis sama): thread gambar
    17 -> 10-11 ms, parser 9 -> 6-7 ms, thread game menunggu renderer 9 -> 3 ms;
  - adegan terberat (40.000 strip, 200.000 vertex): 92% vertex dari simpanan, 0
    berubah, ±22 MB terpakai dari 96 MB. Sisanya pergantian state (±1.000 batch).
- Uji ketahanan: dua run ±17 menit (±4,5 menit waktu game, jam diperlambat 4x), tanpa crash,
  macet, atau galat GPU. **Belum bisa diuji di PC:** gambarnya, fps asli.

## Uji 17 (24 Desember 2026, build 17): freeze lalu force close

- Dua kali dibuka, dua kali berhenti di titik yang sama (37,7 dan 38,6 detik, layar
  judul), tepat sesudah baris `[deko3d] device ready` **kedua**.
- Sebab: kode kept runs memanggil `dk::initialize()` saat run pertama akan
  digambar, padahal fungsi itu selalu membuat perangkat dan antrean GPU baru.
  Perintah frame yang sedang berjalan tertinggal di antrean lama.
- Uji PC tidak menangkapnya karena GPU tiruannya menerima perangkat kedua tanpa
  protes; baris log gandanya ada tetapi terlewat.
- Clock CPU terukur 1796 MHz (`[perf] CPU`, di awal boot). Belum ada data fps.

## Build 18 (24 Desember 2026)

- Memori kept runs (64 MB) diminta sekali saat renderer mulai dan dilepas saat
  renderer ditutup; `dk::initialize()` yang dipanggil lagi tidak membuat perangkat
  baru. Patch 0013 diperbarui.
- Pengaman: kalau game mati dalam ±10 detik sesudah kept runs pertama digambar
  (`logs/kept.trying` masih ada), fitur itu mati untuk build tersebut
  (`logs/kept.off`, baris `[perf] kept models OFF`). Diuji di PC.
- `tools/tests/pc-run`: antrean GPU kedua dilaporkan `RUSAK-GPU`; setiap gambar
  berindeks diperiksa (buffer indeks dan vertex di memori GPU, indeks tidak
  melewati buffer vertex). Build 17 gagal di uji ini, v0.1.0 dan build 18 lolos.
- Uji battle di PC (2 run, 800 detik, jam diperlambat 4x, sampai ±45.000 strip per
  frame): 0 `RUSAK`, tidak ada model yang berubah atau kehabisan memori.

## Uji 18 (24 Desember 2026, build 18): jalan, tidak freeze, masih drop dan tersendat

- Clock CPU terukur **1030 MHz** (bawaan Switch; di run 17 nilai awal 1796 MHz).
  Port tidak mengubah clock; menaikkannya lewat sys-clk / Horizon-OC pilihan
  pengguna.
- Pertempuran ±37-58 fps (run 15: 25-45). Thread gambar tinggal 5-12 ms per frame,
  render 6-14 ms, game menunggu GPU 0,3-0,6 ms: waktu frame sekarang ditentukan
  thread game (17-28 ms), ±82% di antaranya kode terjemahan, tanpa satu titik
  panas. Yang tersisa: PGO, atau clock CPU lebih tinggi.
- Menu tertentu dibatasi GPU (tunggu 10-20 ms di 1280x720) dan penurunan resolusi
  otomatis bereaksi lambat.
- **Sendatan: 80 shader baru dikompilasi di tengah main** (±90 ms satu, di thread
  gambar). 63 di antaranya fragment shader yang hanya berbeda pada acuan alpha
  test, angka yang ditulis langsung ke sumber shader: 922 fragment shader di cache
  ternyata hanya 83 bentuk.
- Splash berkedip di 2%, dan ikon "Start game" saat tidak dipilih jadi kotak gelap.

## Build 19 (24 Desember 2026)

- Acuan alpha test shader cepat dibaca dari uniform (patch 0014), jadi nilai yang
  berubah tidak lagi membuat shader baru. Shader tanpa alpha test sumbernya tidak
  berubah, jadi cache lamanya tetap terpakai; yang memakai alpha test dikompilasi
  sekali lagi.
- Tiap kompilasi shader dicatat di `boot.log` (`shader compiled: ..., N ms`).
- Resolusi otomatis turun sesudah dua blok lambat (tadinya tiga), dua langkah
  sekaligus kalau tunggu GPU di atas 6 ms.
- Splash baru dari `splashscreen.jpg` dengan desain `splashscreen-design.jpg`:
  panel Game Tips, "Now Loading...", bar berbingkai emas berujung bunga, isi merah
  muda dengan kilau, persentase di dalam bar.
- Kedip: framebuffer menu baru ditutup saat gambar splash boot sudah siap, dan
  framebuffer splash boot baru dilepas tepat sebelum swapchain renderer dibuat
  (patch 0014).
- Ikon dan kuas "Start game" saat tidak dipilih digambar seperti tombol lain
  (`tools/make-assets.py`).
- Tes PC: `tev-fast` (8 seed + UAM) dan `frontend` lolos; jalan sampai layar judul
  tanpa `RUSAK`.

## Build 20 (24 Desember 2026): PGO dan shader bawaan

- Shard terjemahan dikompilasi dengan profil (72 berkas) dari permainan di PC
  dengan build `--profile-build`. Untuk mengulang: build profil, mainkan di
  `tools/tests/pc-run` sampai pertempuran, `profile <DIR>`, salin `.gcda` ke
  `~/nx/basara3-nx/profile`, build biasa.
- NRO membawa 1.077 shader yang sudah dikompilasi (dari Switch dan uji PC),
  dipakai untuk yang tidak ada di `cache/shaders.pack`
  (`tools/merge-shader-packs.py` -> `testing_logs/seed-shaders.pack`, tidak
  di-commit).
- Uji battle di PC (800 detik, jam diperlambat 4x): tanpa `RUSAK` atau macet,
  tidak satu pun shader perlu dikompilasi. Pengaruh PGO pada fps baru bisa
  diukur di Switch.

Rilis: aset `basara3-nx.nro` di release `v0.1.0` (repo privat) diganti dengan
build 20 (91.094.852 byte, sha256 7c26aaae...dc30c). Aset lama dicadangkan di
`testing_logs/release-v0.1.0-old.nro`. Versinya tetap 0.1.0, jadi "Update game"
tidak menawarkannya kepada pemain yang sudah di 0.1.0.

## Uji 19 (24 Desember 2026, build 20): lancar, adegan kabur, bar musuh hilang

Performa dinilai cukup oleh pengguna; optimasi dihentikan di sini. Dua masalah
gambar (`testing_logs/run19/shots/`):

- **Adegan cerita dengan mesin game tampak ganda/kabur.** Filter kedalaman bidang
  (`0x807D0610`) menyusun satu gambar 160x112 dari dua salinan EFB: baris 0-79
  dari satu area dan baris 76-111 dari area lain, langsung ke tengah tekstur yang
  sama. Toolkit menganggap tiap salinan sebagai satu tekstur utuh dan meregangkan
  potongan pertama ke seluruh tinggi (1,4x), jadi lapisan kaburnya bergeser.
- **Bar di atas kepala perwira tidak pernah muncul** walaupun opsinya ON.

## Build 21 (24 Desember 2026)

- Salinan EFB sepotong-sepotong (patch 0015, opsi grafis `0x800000`): potongan
  ditulis ke baris yang benar di tekstur yang sudah ada, tanpa shader baru.
- **Bar perwira (patch 0016, bug penerjemah).** Game memberi dan menggambar bar
  itu, tetapi jauh dari pertarungan: di `0x80057E9C` posisi X dan Y-nya hilang,
  hanya Z yang benar. Penerjemah melacak register float mana yang berisi pasangan
  (paired single), tetapi muatan lewat "range" (`IrResolvedLoad`,
  `IrResolvedLoadPair`) tidak menghapus tanda itu, sehingga blok berikutnya
  membaca nilai biasa sebagai pasangan. Uji penerjemah baru gagal tanpa patch dan
  lolos dengannya. Tujuh uji penerjemah lain memang sudah gagal sebelumnya.
  Terjemahan ulang mengubah 26 dari 34.277 fungsi. Bukti di PC: syarat bar
  dipancing dengan `poke`, lalu rekaman GX menunjukkan bar tergambar di
  (47465, 626, 62436), tepat di atas karakternya (47522, 405, 62444); sebelumnya
  di (-100, 3, 62436).
- `YamlDotNet` 15.1.2 di penerjemah kini ditandai punya celah keamanan (NU1903),
  dan toolkit menjadikannya error. `build-basara3.sh` menurunkannya menjadi
  peringatan: pustaka itu hanya membaca `recomp.yml` kita sendiri.
- Menu di dalam game: **+ dan − bersamaan**. Isi: FPS, resolusi dinamis,
  resolusi handheld (720/630/540/480), resolusi docked (1080/900/720/540).
  Tersimpan di `settings.ini` (`resolution_handheld`, `resolution_docked`,
  `dynamic_resolution`; `full_resolution` lama masih dibaca). + atau − sendiri
  baru sampai ke game setelah 70 ms, supaya keduanya bisa dikenali.
- Alat uji PC: `memory BERKAS`, `trace`, `poke PTR OFFSET WORD`.
- Tes PC: `frontend`, `kept-runs`, `strip-path`, `tev-fast` lolos; menu dibuka di
  layar judul, resolusi diganti ke 480 dan gambar langsung menjadi 856x480.
- Uji pertarungan di PC (800 detik, jam diperlambat 4x), layar judul dan
  `lean-shards` lolos tanpa `RUSAK`. Gambarnya sendiri baru bisa dinilai di Switch.

## Uji 20-21 di Switch (25 Desember 2026, v0.1.1)

- Simpan data berjalan: `save_h.bin` di Switch berubah dari yang disalin. Pesan
  "Gagal menyinkronkan data simpanan" adalah menu Sync Data game yang mencari
  simpanan Sengoku BASARA 3 (bukan Utage), jadi wajar gagal.
- Laporan pemain lain (force close di 2% splash): `system/bootstrap` dan `disc`
  tidak ada di kartu SD-nya.
- Keluhan: splash menutup terlalu lama (layar Wii dan pesan muat simpanan ikut
  tertutup), suara OK berbunyi dua kali di sekitar 75% (tombol A otomatis).

## Build 26 (25 Desember 2026): getaran, kunci FPS, splash, PGO ulang

- **Splash** menutupi logo WII-NX dan layar strap Wii lalu selesai 3,2 detik
  setelah `strap_world.arc` dibuka. Pesan simpanan sesudahnya dijawab pemain;
  A otomatis hanya untuk layar strap.
- **Getaran** (`basara3_rumble.cpp`): `WPADControlMotor` 0x805D7510 dan
  `WPADIsMotorEnabled` 0x805D7620 ke motor Switch. "Putar getaran" game
  0x800CF4C8 hanya meneruskan tipe pad nunchuk (bit 0x2); native-nya juga
  meneruskan classic controller (0x4). Ada di pengaturan: nyala/mati dan
  kekuatan 100/75/50/25 (bawaan 50).
- **Kunci FPS** (`basara3_fps.cpp`, mengganti `sGame::setFrameRate` 0x800EA524):
  Mati / 30 / 60. Game sendiri meminta 60 (menu, stage 1 pemain) dan 30 (2
  pemain, cutscene); kecepatan game tetap benar karena berbasis waktu frame.
- **PGO dilatih ulang** karena terjemahan ulang mengubah nama shard: 72 dari 72
  shard yang dipakai punya profil.
- Uji PC: getaran dipicu dengan kode sementara (sudah dibuang), motor menyala
  0,75 pada kekuatan 75% dan mati di akhir; kunci 30 membuat game memakai mode
  30 fps; splash selesai sebelum simpanan dibaca; tes `frontend` lolos.
- Belum terbukti: di pertempuran otomatis PC game tidak pernah meminta getaran
  sendiri, jadi pemicunya di dalam game baru bisa dinilai di Switch. Kunci 60
  pada 2 pemain atau cutscene belum diuji.

## Uji 22 (25 Desember 2026): "sinkronisasi gagal", dan build 29

- Laporan: menu Sinkron Data gagal. Screenshot: simpanan "Sengoku BASARA 3"
  tidak ada. `save_h.bin` Utage sama dengan uji sebelumnya, log tanpa galat
  simpanan.
- Dari program game: Sinkron Data membuka judul lain `SB3J` (0x804E9114,
  0x804EAD58), file `share\savedata.bin`, lalu menggabungkan yang lebih tinggi
  ke simpanan Utage (0x8010EB44, 0x8010EE5C). Bukan kesalahan port: file itu
  memang tidak ada di kartu SD.
- Uji PC dengan kode sementara (sudah dibuang), memanggil pemeriksaan milik game
  (0x8010D278): tanpa file menjawab tidak ada, dengan file tiruan di
  `title/00010000/5342334a/data/share/savedata.bin` menjawab ada. Penggabungan
  dengan simpanan SB3 asli belum diuji (belum punya filenya).
- Build 29: folder itu dibuat saat boot (`basara3_nand.cpp`).

## Build 31 (25 Desember 2026): simpanan Sengoku BASARA 3 kosong

- Pengguna tidak punya simpanan SB3 dan minta diperbaiki di port.
- Format `savedata.bin` SB3: XFS versi `0x291`, 0xF000 byte, 4 byte terakhir
  CRC32 tanpa komplemen akhir. Penulisnya di game: 0x8010D770.
- `basara3_nand.cpp` (`SyncSaveApply`, sekali, setelah 600 pembacaan pad): kalau
  file belum ada, serializer game (0x80684170) menuliskan record kosong ke
  buffer (tanpa lewat NAND game), lalu port menulis filenya. Tidak ada data game
  di repo.
- Uji PC: pemeriksaan game 0x8010E640 menerima file itu (file rusak ditolak);
  penggabungan 0x8010EAC0 dengan simpanan pengguna mengubah 0 byte; file yang
  sudah ada tidak ditimpa; pemain baru tanpa simpanan tetap bisa membuatnya.
- Belum dilihat: alurnya di menu Sinkron Data yang sebenarnya (uji di Switch).

## Run 23 (build 31) dan build 33: optimasi untuk clock bawaan

Run 23 (handheld, lewat 1-2-Switch): CPU 1030 MHz sepanjang sesi (run 20-22: 1543-1616 MHz, dari profil forwarder). Tidak ada crash. Thread game adalah batasnya (adegan berat rata-rata 38,6 fps). Getaran terbukti diminta game (`[rumble] game asks: pattern 0, pad type 1c`). Pengguna minta dioptimasi untuk clock bawaan.

Temuan:
- **PGO build 20-31 tidak pernah terpakai**: `.gcda` tanpa ringkasan diabaikan GCC tanpa peringatan. `tools/profile-summary.py` menambahkannya; build sekarang gagal bila tidak ada fungsi `.text.hot`.
- Sampel thread game: 55% jatuh di instruksi baca (porsi statis 15%); alamat host diambil dari tabel, jadi setiap baca menunggu baca lain dulu.

Build 33 (dicabut, lihat di bawah):
- Alamat host = konstanta + alamat guest untuk seluruh jendela 0x80000000-0x9FFFFFFF (satu blok 512 MB, `--wrap=aligned_alloc`), satu perbandingan untuk cek. Di shard panas, baca tabel 6770 → 97. Salah pointer ke celah dibaca nol, tidak mematikan game. Uji `lean-shards` lolos.
- PGO dilatih ulang: 1222 fungsi panas.
- Kunci FPS **Otomatis**: 60, turun ke 30 rata saat adegan berat.
- Uji PC: main acak 1100 detik tanpa macet/crash; mode otomatis 250 detik berpindah 30/60 dengan benar. Perbandingan kecepatan PC tidak konklusif (adegan menyimpang; qemu tidak meniru latensi memori). **Belum diukur di Switch.**

## v0.1.2 (28 Desember 2026): kembali ke v0.1.1

Atas permintaan pengguna, kode kembali ke v0.1.1 dan hanya tiga hal yang dibawa:
getaran, splash yang selesai sebelum pesan simpanan, dan Sinkron Data (build 26-31).
Dicabut: kunci FPS, akses memori satu blok, dan PGO yang benar-benar aktif (build
33; kodenya masih di commit 2035f1e). Kode terjemahan dikompilasi seperti v0.1.1:
profil PGO tanpa ringkasan, yang diabaikan GCC.

### Build 36-37 (29 Desember 2026): tab, cheat, bahasa (tetap v0.1.2)

- Settings dan menu + dan − memakai tab yang sama (`b3quick::kTabs`), pindah dengan
  L/R: Game, Graphics, Controllers, Cheats, Languages.
- Cheat (`basara3_cheats.cpp`, semua mati di awal): nyawa dan gauge diisi sekali per
  pembacaan pad, hanya di objek pemain; kerusakan dan uang lewat `--wrap` pada
  `func_801291C0` dan `func_800F1E98`. Kode terjemahan tidak berubah dan tidak perlu
  diterjemahkan ulang (semua pemanggilnya ada di shard lain). Yang diubah hanya
  jumlah kerusakannya, jadi bos yang belum boleh kalah tetap diatur game.
- Bahasa: semua teks port di `basara3_text.inc`; `make-assets.py` membuat huruf
  untuk setiap karakter di berkas itu (Kiril dari DejaVu, Jepang dari Noto Sans CJK:
  `apt install fonts-noto-cjk`) dan satu gambar splash per bahasa. Aset dilewati
  bila bahannya tidak berubah.
- Uji `frontend`: setiap teks tiap bahasa punya huruf dan muat di layarnya.
- Uji PC (build 38, 260 detik, dua game bersamaan, dengan dan tanpa cheat): tidak ada
  crash atau macet. Nyawa yang dipaksa ke 1000 kembali ke 32000, gauge Basara ke
  20000 dan Sengoku Drive ke 10000; tanpa cheat tidak. Sekali pukul: `2122 -> 1000000`
  di log. Pindah tab ke Languages dan memilih Jepang dari menu + dan − tersimpan.
- Dengan perintah `call` baru di `pc-run` (menjalankan fungsi asli game di thread game):
  dua pukulan 5000 ke pemain, nyawa tetap 32000 dengan cheat dan turun ke 27000 lalu
  22000 tanpa cheat; uang 100 tercatat 1000 di save dengan cheat dan 100 tanpa cheat.
  Belum dilihat: serangan musuh dan uang yang didapat dengan bermain biasa.
- Kecepatan di PC tidak bisa dinilai kali ini: PC sedang dipakai build lain, dan game
  tanpa cheat juga lambat (66-159 ms per gambar, dengan cheat 92-165 ms).

## Run 24 (build 38) dan build 39: framedrop di clock bawaan

Run 24 (handheld, lewat 1-2-Switch): CPU 1007-1085 MHz sepanjang sesi, tidak ada crash. Screenshot di `run24/shots` berasal dari game lain; jangan dipakai.
- Pertempuran 29-45 fps di adegan berat. Tunggu GPU hanya 0,4-0,5 ms per gambar dan thread render menganggur 64%: thread game batasnya, bebannya tersebar (fungsi terbesar 1%).
- Menu: resolusi dinamis naik terlalu cepat lalu turun lagi (detik 44, 59, 84; di run 23 sembilan kali turun), tiap kali 1-2 detik stutter.

Build 39 (masih versi 0.1.2, belum dirilis):
- Atas persetujuan pengguna, dua hal dari build 33 dipasang lagi: akses memori satu blok (`guest_map.inc`, `--wrap=aligned_alloc`) dan PGO yang benar-benar aktif (dilatih ulang, 1227 fungsi panas). Kunci FPS **tidak** ikut.
- Resolusi dinamis (`basara3_resolution.inc`): turun langsung sampai tiga langkah bila tunggu GPU > 6 ms, lalu tidak naik selama 45 blok (60 gambar per blok), berlipat sampai 180. Diuji di `tests/frontend`.
- Profiler satu kali per sesi, hanya bila GPU bukan penyebabnya.
- `tests/lean-shards`: tiap fungsi di prosesnya sendiri; fungsi yang jatuh di kode asli tidak lagi menghentikan yang lain. 399 fungsi, 7387 jalannya, 0 berbeda.
- Uji main di PC 249 dan 404 detik: tidak ada macet/crash. Kecepatan PC tidak membuktikan apa pun (adegan berbeda dari build 38, qemu). **Belum diukur di Switch.**

## Run 25 (build 39) dan build 40

Run 25: CPU 1007-1085 MHz, build 39 **lebih lambat** dari build 38 di pertempuran (median 32 vs 24 ms pada jumlah gambar GPU serupa). Penyebab: `guest_lean.h` yang dipasang lagi tidak mengenal locked cache (0xE0000000, dipakai animasi), sehingga ~2,4 juta akses per detik lewat jalur lambat. Uji PC build 39 sudah memperlihatkannya di `[mem] slow path`, tapi tidak diperiksa.

Build 40:
- Locked cache jadi tempat kedua di jalur pendek; `tests/lean-shards` juga mengujinya (219 fungsi, 0 berbeda).
- PGO: tata blok `stc` dan `-freorder-blocks-and-partition`, dilatih ulang (1108 fungsi panas).
- Profiler hanya menyala di pertempuran (>= 400 gambar GPU per frame).
- Uji PC 404 detik: bersih, tidak ada lagi akses lambat 0xE0 atau 0x81. Kecepatan PC tetap bukan ukuran (adegan berbeda). **Belum diukur di Switch.**
- Mulai sekarang periksa baris `[mem] slow path` setiap uji: selain 0xCC (FIFO) harus nyaris kosong.

## run_switch_lain_2 (v0.1.3) dan build 43 (v0.1.4): freeze dua pemain

- Switch orang lain, TV, dua pemain, 37 menit; berhenti di pertempuran. `console.log`: `fatal: a frame's commands are more than 4096 KB`. Jatah perintah GPU per gambar tetap 4 MB; split screen ramai (rata-rata sampai 1.700 draw per gambar) melewatinya dan port memanggil `abort`. Batas itu ada sejak awal, bukan dari v0.1.3. `boot.log` tidak memuat pesannya: baca `console.log`.
- Patch 0017: blok tambahan 2 MB, disimpan per slot gambar dan dipakai lagi. `[deko3d] a frame's commands passed ...` di log saat pertama kali terjadi.
- Uji PC: build dengan jatah dikecilkan ke 128 KB melewati batas sejak detik 45 dan selesai bersih (249 detik); build biasa juga bersih. Dua pemain dan jatah 4 MB yang penuh belum diuji.
- Performa sesi itu: rata-rata 28,4 ms per gambar, CPU 1017-1020 MHz.
