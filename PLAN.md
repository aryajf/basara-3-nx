# Rencana Recomp Port: Sengoku Basara 3 Utage (Wii → Nintendo Switch)

Status (22 Desember 2026): Fase 0–1 selesai, Fase 2 berjalan (uji 11: input dan video jalan, layar memuat tidak selesai; penyebabnya diperbaiki di build 12, menunggu uji 12).
Detail: [docs/STATUS.md](docs/STATUS.md), fakta disc: [docs/FACTS.md](docs/FACTS.md).

## Tujuan

Homebrew Switch (`.nro`) yang menjalankan *Sengoku Basara 3 Utage* secara
native lewat **static recompilation** (PowerPC → C++ → ARM64), dengan renderer
GX native di atas deko3d. Dibuat dari disc milik sendiri.

## Pendekatan

- **Toolkit yang sama dengan basara-2-nx**, yang sudah berjalan stabil di
  Switch (55–60 fps di pertarungan): nx-mod (libdol-nx + libwii-nx), dengan
  patch `0001`–`0005` dari proyek itu. Pohon toolkit di WSL (`~/nx/libdol-nx`)
  dipakai bersama; proyek game ini di `~/nx/basara3-nx`.
- **Engine berbeda.** Basara 2 Heroes memakai engine lama Capcom dengan CRI
  ADX/Sofdec; Basara 3 Utage memakai **MT Framework**, video Mobiclip, stream
  DSP ADPCM, dan SDK RVL 2010. Native khusus basara2-nx (frame pacing,
  skinning, video, tabrakan) terikat alamat dan engine lama, jadi tidak dipakai
  ulang. Yang dipakai ulang: native generik (diagnosa heap), alat analisis,
  alur bring-up, dan pelajaran dari 48 putaran uji Basara 2.
- **Bring-up langsung di Switch.** libdol-nx tidak punya build runtime PC.
  Dolphin dipakai sebagai acuan perilaku.

## Pelajaran dari basara-2-nx yang langsung diterapkan

1. `system/bootstrap/shared2` wajib di kartu SD (uji 2 Basara 2): disalin
   otomatis oleh `--stage`.
2. Fungsi init OS yang menulis register hardware tak-teremulasi harus di-bind
   manual (uji 3): `__OSInterruptInit`, `__OSInitMemoryProtection`,
   `OSExceptionInit` sudah di `bindings.manual.json`.
3. **Jangan** bind `DVDInit` (uji 4): native-nya melewati `__DVDFSInit` game.
4. Frame pacing lewat breakpoint FIFO GX / token draw-sync bisa membuat game
   macet setelah beberapa frame (uji 5–6). Kalau gejala yang sama muncul,
   cari callback `GXSetBreakPtCallback` dan pemanggil `GXSetDrawSync` milik
   MT Framework dan buat native seperti `basara2_gxbreakpt.cpp`.
5. Log terpotong kalau game ditutup lewat HOME (uji 7): butuh menu port dengan
   "keluar dengan rapi" (dari `basara2_portmenu.cpp`).

## Fase

### Fase 0: Lingkungan — selesai

- [x] WSL2 Ubuntu, devkitPro, .NET 8, UAM, toolkit nx-mod dengan patch (dari basara-2-nx).
- [x] DolphinTool 2609 (dari basara-2-nx).
- [x] Struktur repo, `.gitignore`, `testing_logs/`, `output/`.

### Fase 1: Pengenalan disc — selesai

- [x] Verifikasi dump (hanya masalah Low: image rebuild) dan ekstrak ke `output/disc`.
- [x] SDK, middleware, engine, RSO, isi filesystem: [docs/FACTS.md](docs/FACTS.md).
- [ ] Frame rate asli dan controller (perlu dimainkan).

### Fase 2: Spike kelayakan — selesai

- [x] `wiinx-new-game`, peta fungsi (33.769), pemindaian native (323 + 3 manual), global (60), layout OS.
- [x] Terjemahan penuh dan `basara3-nx.nro` (build 2, 22 Desember 2026).
- [x] Uji 1 di Switch: NAND dan guest entry tercapai, berhenti di `OSInit` (versi IOS, arena menimpa stack).
- [x] Uji 2 (build 3): lewat `OSInit`, 4 frame pertama, lalu macet di penantian flip.
- [x] Uji 3 (build 4): game berjalan sampai menu; menyimpan memunculkan kesalahan.
- [x] Uji 4 (build 5): save terbentuk; berhenti di video pembuka (fungsi Mobiclip hilang dari peta).
- [x] Uji 5–8 (build 6–8): save termuat, video pembuka jalan, input berfungsi.
- [x] Uji 11 (build 11, diagnosis): penyebab macet di layar memuat ketemu, yaitu thread yang selesai membangunkan thread utama.
- [x] Uji 12 (build 12): layar memuat selesai; menu, pilih karakter dan gameplay tampil.

**Gerbang:** game mencapai log/frame pertama di Switch.

### Fase 3: Bring-up sampai title screen

- [x] Perbaiki macet/crash dari log uji (MMIO terblokir, DVD, thread, frame pacing).
- [ ] Grafis: logo Capcom → menu (TEV/shader MT Framework, EFB copy, NW4R G3D).
- [ ] Video Mobiclip (`.mo`) dan stream audio `.dspw`.
- [x] Menu di dalam game (+ dan − bersamaan): FPS, resolusi dinamis, resolusi handheld/docked (build 21).
- [ ] Menu di dalam game: keluar rapi, keybinding.

**Gerbang:** title screen tampil benar dan input menu berfungsi.

### Fase 4: Gameplay penuh

- [ ] Input (Classic Controller / pemetaan Joy-Con), 2 pemain.
- [ ] Satu stage selesai tanpa crash, audio, save NAND.
- [ ] HOME Menu Wii (`hbm.rso`): terjemahkan modul (`wiinx-rso build`) atau blokir.

### Fase 5: Performa

- [x] Build 13: shader TEV cepat, deretan strip, thread gambar, tekstur tetap, clock, resolusi menyesuaikan, arah kamera.
- [x] Uji 13 (build 13): stabil; judul 60 fps, menu 48-60, gameplay 13-31 fps. Pembatas: thread game, kode terjemahan 290 MB.
- [x] Clock tidak diubah port lagi (permintaan pengguna: lewat sys-clk/Horizon-OC).
- [x] Build 14: akses memori ramping, jendela pipa GX, `-O2` (patch 0011).
- [x] Uji main di PC tanpa konsol (`tools/tests/pc-run/`): crash, macet, simpanan, kebocoran memori.
- [x] Uji 14 (build 14): jauh lebih lancar; pertempuran ramai masih drop di clock bawaan.
- [x] Build 15: kode terjemahan diramping (`lean-shards.py`, patch 0012).
- [x] v0.1.0: menu awal, splash + bar muat, update dari GitHub Releases, ikon, nama.
- [x] Uji 15 (v0.1.0): menu, splash, update jalan; pertempuran 25-45 fps.
- [x] Build 17: model tersimpan di memori GPU (patch 0013), boot.log di thread lain, splash baru.
- [x] Uji 17: freeze di layar judul (perangkat GPU dibuat dua kali); diperbaiki di build 18.
- [x] Uji 18: tidak freeze, pertempuran 37-58 fps di 1030 MHz; sendatan = kompilasi
  shader; kedip splash di 2%, ikon Start game gelap.
- [x] Build 20: PGO dan shader bawaan. Uji 19: performa cukup, optimasi dihentikan (permintaan pengguna).
- [ ] Uji 20 (build 21): adegan cerita tidak kabur, bar perwira muncul, menu + dan −.
- [x] v0.1.2: v0.1.1 ditambah getaran, splash sampai layar strap, Sinkron Data (kunci FPS dan optimasi build 33 dicabut, permintaan pengguna).
- [x] v0.1.2 (29 Desember 2026): pengaturan dalam tab, tab Cheats, tab Languages (English/Indonesia/Jepang/Rusia).
- [ ] Uji v0.1.2 di Switch: getaran saat bertarung, splash, suara ganda, Sinkron Data, tab, cheat, bahasa.
- [ ] Cabut profiler sementara di `basara3_perf.cpp`.

### Fase 6: Polish & distribusi

- [ ] Ikon, splash, start menu, rilis hanya kode/konfigurasi/patch (GPL-3.0).

## Risiko

| Risiko | Dampak | Mitigasi |
|---|---|---|
| Kode 2x lebih besar dari Basara 2 (8,2 MB) | Build lebih lama, RAM kompilasi | `--jobs 4`, build ulang inkremental |
| MT Framework: frame pacing/threading berbeda | Macet di awal | Pelajaran uji 5–6 basara2-nx, dump thread (`threads.py`) |
| Mobiclip (`ACTIMAGINE_MO`) didekode software di thread game | Video lambat | Native untuk dekoder kalau perlu (Fase 5) |
| `hbm.rso` belum diterjemahkan | Crash saat HOME Menu Wii | Jangan buka; nanti `wiinx-rso` |
| Toolkit dipakai bersama basara2-nx | Perubahan toolkit merusak build lain | Patch toolkit baru selalu dicek di kedua game |
- [x] Build 39 lebih lambat (locked cache di jalur lambat). Lama: Build 39 (akses memori satu blok, PGO aktif, resolusi dinamis tenang): ukur di Switch, bandingkan dengan run 24.
- [ ] Build 40: ukur di Switch, bandingkan dengan run 24 dan 25.
- [ ] v0.1.3 (29 Desember 2026): build 40 (akses memori satu blok termasuk locked cache, PGO aktif, resolusi dinamis tenang). Belum diuji di Switch.
- [ ] v0.1.4: freeze pertempuran dua pemain (patch 0017); uji dua pemain lama di Switch.
