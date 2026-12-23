# basara3-nx

Sengoku Basara 3 Utage (`S3HJ08`, revisi 0, NTSC-J) sebagai program Switch
(`.nro`) lewat static recompilation dengan
[libdol-nx](https://github.com/nx-mod/libdol-nx) + [libwii-nx](https://github.com/nx-mod/libwii-nx).

Folder ini adalah proyek game untuk toolkit nx-mod. Isinya hanya konfigurasi
dan kode native buatan sendiri. Disc, kode hasil terjemahan, dan `.nro` tidak
pernah ada di sini: semuanya dibuat ulang dari disc milik sendiri.

| File | Isi | Asal |
|---|---|---|
| `recomp.yml` | proyek translator: entry point, basis SDA, peta fungsi, letak libdol-nx | `wiinx-new-game`, lalu `function_map` dan `display_name` ditambah |
| `game.toml` | identitas disc + SHA-256 `main.dol` | `wiinx-new-game` |
| `bindings.json` | alamat native SDK di game ini | `wiinx-scan scan` + `wiinx-find-globals --bind` + `bindings.manual.json` |
| `bindings.manual.json` | binding yang dicari manual (fungsi init OS yang menyentuh hardware) | `tools/analysis/mmioscan.py` + `fninfo.py`, dibandingkan dengan basara2-nx |
| `globals.json` | alamat variabel global SDK | `wiinx-find-globals` |
| `nro.ini` | judul, pembuat, versi NRO | ditulis tangan |
| `native/basara3_game.cpp` | layout scheduler OS milik game ini | `wiinx-scan os-globals` |
| `native/basara3_heapcheck.cpp` | diagnosa heap libnx (`logs/heap.log`) | dari basara2-nx |

## Build

Dari root repo, di WSL2:

```sh
tools/build-basara3.sh output/disc --stage output --recomp output/recomp
```

Detailnya ada di `../../README.md`. Status: `../../docs/STATUS.md`.
