# Fakta game: Sengoku Basara 3 Utage (Wii, `S3HJ08`)

Hasil Fase 1 (22 Desember 2026). Semua angka dibaca langsung dari disc milik
sendiri dengan Dolphin 2609 (`DolphinTool`) dan tool libdol-nx.

## Disc

| Item | Nilai |
|---|---|
| Judul internal | `BASARA3H` (戦国BASARA3 宴) |
| Game ID / Title ID | `S3HJ08` / `000100005333484a` |
| Revisi / region | 0 / NTSC-J |
| IOS (dari TMD) | IOS56 |
| Ukuran image | 4.005.724.160 byte |

### Verifikasi dump

`DolphinTool verify`: CRC32 `a2d53c6a`, SHA-1 `bacbb2e3fcd4eef851075644f2f5a874e6b247ba`.
Masalah yang dilaporkan, semuanya **Severity: Low**:

- partisi update tidak ada;
- partisi data tidak di posisi normal;
- partisi DATA tidak ditandatangani dengan benar (fakesigned);
- ukuran image tidak lazim.

Artinya image ini hasil *rebuild*/trim (mis. dari WBFS atau NKit), bukan dump
1:1 Redump. Tidak ada kesalahan hash blok, jadi isi partisi game utuh.
`tools/extract-disc.ps1` hanya menolak dump untuk masalah Medium/High. Untuk
build yang bisa direproduksi, pakai SHA-256 `main.dol` di bawah sebagai acuan.

## Executable

| Item | Nilai |
|---|---|
| `main.dol` | 9.416.832 byte |
| SHA-256 | `8d1abfe2c0eb9b4d79a95a51c5e071efb18114f7df2c67474a3ad11c5e10f47b` |
| Entry point | `0x80004050` |
| text0 (`.init`) | `0x80004000` + `0x2720` |
| text1 (`.text`) | `0x80006800` + `0x82CDE0` (8,2 MB kode, ±2x Basara 2) |
| BSS | `0x808F3420` + `0xCF1B0` |
| `_SDA_BASE_` (r13) / `_SDA2_BASE_` (r2) | `0x808FA520` / `0x808FC1C0` |
| Fungsi (`wiinx-refresh-map`) | 33.769 titik awal, 1.424 bernama; translator menambah 214 dari prolog |
| Modul RSO | `files/nativeWii/rso/hbm.rso` + `.sel` (HOME Menu), dimuat saat runtime |

`hbm.rso` belum ikut diterjemahkan: `wiinx-rso build` butuh alamat muat
modul yang diputuskan game saat berjalan. Selama HOME Menu Wii tidak dibuka,
modul ini tidak dimuat.

## SDK dan middleware

Dari banner `<< ... >>` di `main.dol` (`wiinx-scan builds`):

| Library | Build |
|---|---|
| RVL_SDK AI, AX, DSP, DVD, ENC, EXI, GX, KPAD, NAND, OS, SC, SI, VI, WPAD | 23 Agu 2010 (`0x4302_145`) |
| NW4R G3D | 22 Des 2009 (`0x4302_158`) |
| RVL_MWM ACTIMAGINE_MO (Mobiclip, video `.mo`) | 23 Feb 2010 |

- Engine: **MT Framework** Capcom (string `---MTFramework information---`,
  kelas `rMovieOnDisk`, `sMovie::Player`, `sPad::Pad`, `sBasaraPad::cPadCheck`,
  `rSoundSourceDSPADPCM`). Berbeda total dari engine Basara 2 Heroes (CRI
  ADX/Sofdec, AFS), jadi native khusus basara2-nx tidak bisa dipakai ulang.
- Tidak ada banner `PAD`: controller GameCube tidak didukung (`PAD::Init` juga
  tidak ditemukan scanner).

### Hasil pemindaian native

- **323 binding** dari signature + `wiinx-find-globals`
  (`VISetPreRetraceCallback`, `VISetPostRetraceCallback` lewat register).
  SDK 2010 lebih dekat ke signature libdol-nx daripada SDK 2006 Basara 2,
  sehingga `EXIInit`, `SIInit`, `DSPAddTask`, `AICheckInit`, `GXSetIndTexMtx`
  langsung ditemukan.
- **3 binding manual** (`bindings.manual.json`), dicari dengan
  `tools/analysis/mmioscan.py` + `fninfo.py` dan dicocokkan dengan fungsi yang
  sama di Basara 2:
  - `__OSInterruptInit` = `0x805BF890` (tulis `PI 0xCC003004` dan
    `HW_PPCIRQMASK 0xCD000034`, urutan panggilan identik);
  - `__OSInitMemoryProtection` = `0x805C0990` (tulis `MI 0xCC004010/0xCC004020`,
    5x `__OSSetInterruptHandler`, `OSRegisterShutdownFunction`);
  - `OSExceptionInit` = `0x805B9460` (memcpy vektor + DCFlushRangeNoSync +
    ICInvalidateRange, tepat sebelum `__OSSetExceptionHandler` `0x805B96C0`).
- Belum ter-bind dan perlu diperhatikan saat uji: `GXSetDrawSync`,
  `GXEnableBreakPt`/`GXDisableBreakPt` (frame pacing; Basara 2 butuh native
  khusus), seluruh `NAND::*` tingkat tinggi (save), `OSGetCurrentThread`,
  `OSSleepTicks`, `OSReport`/`OSPanic`, `KPAD::Read`, `WPAD::*`.
- 60 variabel global SDK (`globals.json`). Layout scheduler OS ditemukan
  otomatis di `SelectThread` `0x805C295C` (`native/basara3_game.cpp`).
- Fungsi lain yang menyentuh register tak-teremulasi (`testing_logs/mmioscan.txt`):
  handler interrupt/IPC/exception (`__AIDHandler`, `0x805A5840`, `0x805A5AA0`,
  `0x805BBD20`, `0x805BFCC0`), `AIStopDMA` `0x805590F0`, `0x80559400` (AI),
  `0x805D53F0` (GPIO `0xCD0000C0`, inisialisasi WPAD/sensor bar). Sisanya positif
  palsu konstanta `0xCCCC....`.

## Isi filesystem (`files/nativeWii/`)

| Folder | File | Ukuran | Isi |
|---|---|---|---|
| `rom/` | 6.628 | 1,4 GB | arsip MT Framework `.arc` (stage, player, enemy, effect, demo, ...) |
| `sound/stream/` | 12.894 | 1,8 GB | stream DSP ADPCM `.dspw` (bgm, event, voice) |
| `movie/` | 27 | 342 MB | video Mobiclip `.mo` (opening, ending, staff) |
| `system/` | 26 | 3 MB | font, shader (`shaderWii.arc`, `.tev`), HOME button |
| `rso/` | 2 | 268 KB | `hbm.rso` + `hbm.sel` |

## Frame pacing (MT Framework)

Objek `sMain` ada di `*(r13 - 25928)` = `0x809F2650`:

| Offset | Isi |
|---|---|
| 56 | frekuensi dasar, 60.0 |
| 60 | fps maksimum yang diminta adegan |
| 68 | fps terukur |
| 104 | delta frame (dipakai logika game) |
| 112 | delta terbesar; 2.0 di mode 60 fps, jadi di bawah 30 fps game melambat |

`0x800EA524(sGame, fps)` menyetelnya: stage satu pemain 60 (`0x80015F14`), dua
pemain dan cutscene cerita 30 (`0x80335774`, `0x803359F4`). Terbaca saat berjalan (uji
PC, build 14): menu 60, pertempuran cerita `st030` dengan dua tokoh 29,97.

## Yang diandalkan kode terjemahan ramping (build 15)

- `GQR0` selalu 0: hanya `__OSPSInit` (`0x805B9814`) yang menulisnya, dengan nilai 0.
  Jadi `psq_l`/`psq_st` dengan GQR0 selalu sepasang float biasa. GQR2-7 ditulis di
  beberapa tempat (pustaka NW4R) dan tetap diterjemahkan umum.
- MEM1 satu blok utuh di alamat host (24 MB); diperiksa saat mulai (`[lean]` di `boot.log`).
- Fungsi matriks SDK `PSMTX*` dan pasangan `805F8890`, `805FB8D0`, `805FBFD0`, `805FC470`,
  `805FE540`, `805FEA20`, `80600420` adalah kode terpanas di pertempuran (uji 14).

## Pemain, nyawa, uang (untuk cheat)

Petunjuk awalnya kode Gecko komunitas untuk S3HJ08 (forum WiiRd, topik 9022),
lalu dibaca ulang di DOL:

| Apa | Di mana |
|---|---|
| Manajer game | `[0x808F3498]` (r13 - 28808); status pemain 1/2 di +0x230/+0x234 |
| Status karakter | +0x1C0 badan, +0x204 nyawa, +0x208 nyawa maks, +0x220 gauge Basara, +0x224 maksnya |
| Badan karakter | +0x8B0 status, +0x14A0 gauge Sengoku Drive (penuh 10000) |
| Terima kerusakan | `0x801291C0`(badan, info): info +4 jumlah (float), +0x20/+0x24 penyerang |
| Setter nyawa | `0x80149F30`(status, nilai); -1 = kalah |
| Tambah uang | `0x800F1E98`(manajer, jumlah, dihitung sebagai pendapatan), batas 9.999.999 |

## Belum diketahui

- Controller: Wii Remote + Nunchuk pasti. Classic Controller sangat mungkin:
  *Sengoku Basara 3* Wii dijual dalam paket "Classic Controller PRO (Shiro)
  pack" (Mei 2010, https://www.4gamer.net/games/094/G009450/20100527046/), dan
  *Utage* (10 Nov 2011) memakai engine yang sama; belum dikonfirmasi dari
  halaman resmi atau di Switch. wii-nx menyajikan pad Switch sebagai Wii
  Remote + Classic Controller.
