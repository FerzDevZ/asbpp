# Rencana

[English](PLAN.md) | Bahasa Indonesia

## Status

| Milestone | Status | Kriteria keluar |
| --- | --- | --- |
| M0 Repositori, API core, CI | built and tested | `scripts/test.sh` lulus |
| M1 Mesin keputusan | built and tested | 140 pemeriksaan lulus; 0.04 us per sampel |
| M2 Include Pawn dan konfigurasi | built, kompilasi belum diuji | include terkompilasi dengan `pawncc` |
| M3 Komponen open.mp | built and load tested | library termuat; entry point mengembalikan identitasnya |
| M4 Plugin SA-MP | code written, unverified | plugin terbangun dan termuat pada 0.3.7 |
| M5 Integrasi gamemode | not started | radius dan gate HUD terpasang pada sebuah gamemode |
| M6 Validasi beban | not started | 100 bot selama 60 menit tanpa flapping |

Milestone dinyatakan selesai setelah kriteria keluarnya terbukti, bukan setelah
kodenya tersedia.

## M1 Mesin keputusan (selesai)

- [x] Smoothing EWMA berbasis waktu
- [x] Skor ternormalisasi dengan `client_penalty`
- [x] Ambang masuk dan keluar dengan dead band
- [x] Dwell 3 detik untuk penurunan dan 10 detik untuk kenaikan, cooldown 5 detik
- [x] Satu tier per perubahan, tidak ada pekerjaan pada batas bawah maupun atas
- [x] Pacing HUD dengan re-anchor grid
- [x] Test: kondisi sehat, overload, lonjakan tunggal, dead band, cooldown,
      pemulihan, laju HUD, lifecycle, tier paksa, default konfigurasi, penolakan
      konfigurasi
- [x] Benchmark mikro pada binary test

Terbuka: pemutaran ulang rekaman ping dan sync dari produksi untuk kalibrasi
ambang.

## M2 Permukaan Pawn

- [x] `pawn/asbpp.inc` dengan 10 native dan 3 stock
- [x] `examples/asbpp.ini` dengan seluruh kunci terdokumentasi
- [x] `examples/gamemode_example.pwn`
- [ ] Kompilasi contoh dengan `pawncc` di CI

## M3 Komponen open.mp

- [x] Terkompilasi terhadap open.mp-sdk `08cc69a` (server 1.6.7.3218) dengan
      `-Wall -Wextra`
- [x] `ComponentEntryPoint` diekspor; `tests/load_component.cpp` memuat library
      dan membaca nama, versi, serta UID melalui ABI SDK
- [x] `IPlayer::getPing()` sebagai sumber ping utama
- [x] State ditambahkan saat connect, dihapus saat disconnect
- [x] `ASBPP_ReloadConfig` membaca ulang `asbpp.ini`
- [ ] Ganti UID sementara `0x4153425050500001` dengan UID yang diterbitkan di
      `https://open.mp/uid`
- [ ] Pastikan pada server berjalan bahwa 10 native ter-resolve di dalam script
- [ ] Pastikan dua client dengan profil link berbeda mencapai tier berbeda

## M4 Plugin SA-MP

- [ ] Build terhadap SDK plugin SA-MP
- [ ] Pastikan konvensi `params[]` dan nilai kembali pada server berjalan
- [ ] Hapus state setelah 60 detik tanpa paket
- [ ] Samakan perilaku tier dengan M3 untuk client yang identik
- [ ] Terbitkan sebagai `ASBPP.so` dan `ASBPP.dll` untuk `plugins/`

## M5 Integrasi gamemode

- [ ] Clamp per object untuk streamer Incognito sebagai referensi
- [ ] Gate timer HUD pada gamemode contoh
- [ ] Pengukuran: client yang dibatasi menerima object dan penulisan TextDraw
      lebih sedikit per detik, sedangkan client sehat tidak berubah

## M6 Validasi beban

- [ ] 100 bot pada tiga profil link (bagus, seluler, buruk)
- [ ] 60 menit: tanpa flapping, memori stabil, delta CPU di bawah 2 % pada 100 pemain
- [ ] Perubahan tier diagregasi menjadi histogram pada `log_level=1`

## Risiko

| Risiko | Dampak | Mitigasi |
| --- | --- | --- |
| Sebagian build client melaporkan sync secara tidak konsisten | `sync_hz` menjadi derau | Bobot ternormalisasi; ping dan jitter tetap menentukan |
| Script mengabaikan budget | Tidak ada efek yang terlihat | M5 menyertakan integrasi yang berjalan, bukan hanya API |
| Penurunan tier dianggap lag | Pemain menilai tidak adil | Hanya radius dan refresh yang berubah; dwell dan cooldown membatasi frekuensi |
| Kedua adapter menyimpang | Perilaku berbeda per server | Kebijakan hanya berada di core |

## Versi

- `0.1.x`: core dan kedua adapter, tanpa integrasi
- `0.2.x`: contoh integrasi, diagnostik, reload
- `1.0.0`: default terkalibrasi dengan bukti 100 bot
