# ASBPP

[English](README.md) | Bahasa Indonesia

Budget streaming per pemain untuk server open.mp dan SA-MP 0.3.7.

## Tujuan

Seluruh pemain memakai client stock 0.3.7 yang sama, sehingga server harus
menentukan sendiri berapa banyak data yang dikirim ke setiap pemain. ASBPP
menilai kualitas koneksi pemain berdasarkan ping, jitter, dan laju paket sync
yang benar-benar diterima, kemudian memilih satu dari empat tingkat budget yang
mengatur radius streaming, laju pembaruan object, dan laju pembaruan HUD.

Seluruh proses berjalan di sisi server. Tidak ada patch client, launcher
kustom, model 0.3.DL, maupun TXD kustom.

## Status

| Bagian | Status | Bukti |
| --- | --- | --- |
| Mesin keputusan dan konfigurasi | built and tested | `./scripts/test.sh` |
| Include Pawn | built, kompilasi belum diuji | - |
| Komponen open.mp | built and load tested | `./scripts/build-openmp.sh` |
| Plugin SA-MP 0.3.7 | code written, unverified | - |
| Integrasi di gamemode | not started | - |
| Validasi 100 bot | not started | - |

Kedua perintah pada kolom bukti dijalankan sebelum commit terakhir dan
hasilnya sesuai dengan tabel di atas.

## Persyaratan

- open.mp 1.6.x, atau SA-MP 0.3.7 untuk build plugin.
- Compiler C++17 untuk membangun komponen.
- Client 0.3.7 jenis apa pun. Fitur ini tidak memerlukan client khusus.

## Pemasangan di open.mp

```bash
./scripts/build-openmp.sh          # menghasilkan build/ASBPP.so
cp build/ASBPP.so  /path/to/server/components/
cp examples/asbpp.ini /path/to/server/
```

Setelah server dijalankan, log akan memuat baris berikut:

```
[ASBPP] loaded, enabled=1, start_tier=normal
```

## Pemasangan di SA-MP 0.3.7

Plugin dibangun menggunakan SDK plugin SA-MP, lalu `ASBPP.so` diletakkan di
direktori `plugins/` dan didaftarkan pada `server.cfg`. Build ini belum diuji;
lihat `docs/PLAN.id.md` bagian M4.

## Penggunaan

Sampler dijalankan dari callback `OnPlayerUpdate`:

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}
```

Pembaruan HUD dibatasi dengan `ASBPP_HUDDue`:

```pawn
if (!ASBPP_HUDDue(playerid)) return 0;
UpdateSpeedo(playerid);
```

Jarak object disesuaikan dengan budget pemain:

```pawn
CreateDynamicObject(model, x, y, z, 0.0, 0.0, 0.0, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

Daftar native lengkap tersedia di `docs/API.id.md`. Contoh integrasi utuh
tersedia di `examples/gamemode_example.pwn`.

## Tingkat budget

| Tier | Radius | Object Hz | HUD Hz | Profil client |
| --- | --- | --- | --- | --- |
| 0 | 60 m | 8 | 4 | perangkat seluler, banyak paket hilang |
| 1 | 100 m | 12 | 6 | perangkat seluler, koneksi sedang |
| 2 | 150 m | 20 | 10 | default |
| 3 | 250 m | 30 | 20 | PC, ping rendah |

Skor di atas 0.68 selama 3 detik menurunkan tier satu langkah. Skor di bawah
0.35 selama 10 detik menaikkan tier satu langkah. Perubahan dibatasi maksimal
satu kali per 5 detik. Seluruh ambang dan laju diatur melalui `asbpp.ini`.

## Konfigurasi

`examples/asbpp.ini` memuat seluruh kunci beserta keterangannya. Nilai yang
tersedia mencakup ambang ping dan jitter, bobot skor, durasi dwell, cooldown,
serta radius dan laju untuk setiap tier. Berkas yang tidak valid ditolak
seluruhnya dan nilai sebelumnya tetap dipakai.

## Build dan pengujian

```bash
./scripts/test.sh           # core dan 140 pemeriksaan, tanpa dependensi
./scripts/build-openmp.sh   # komponen; SDK diunduh ke .deps/
```

Hasil eksekusi terakhir:

```
bench: 600k samples (1000 players x 600 s sim) in 21.1 ms, 0.04 us/sample
140 checks, 0 failures
name=ASBPP version=0.1.0 uid=4707178948244537345 supported=1
```

## Dokumen

| Dokumen | Isi |
| --- | --- |
| `docs/DESIGN.id.md` | alasan desain, sinyal, skor, batas, mode kegagalan |
| `docs/API.id.md` | referensi native dan contoh pemakaian |
| `docs/PLAN.id.md` | milestone, sisa pekerjaan, risiko |
| `README.md` | versi Inggris dari dokumen ini |

## Batas

ASBPP tidak dapat menaikkan batas engine, yaitu 2048 TextDraw global, 256
TextDraw per pemain, dan 1000 object. Batas tersebut ditentukan oleh client.
Yang dapat dilakukan adalah mencegah server membebani client melebihi
kemampuannya.

## Lisensi

MIT. Lihat `LICENSE`.
