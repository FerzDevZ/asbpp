# Rencana

[English](PLAN.md) | Bahasa Indonesia

Milestone dinyatakan selesai setelah kriteria keluarnya terbukti, bukan setelah
kodenya tersedia.

## Status

| Milestone | Status | Kriteria keluar |
| --- | --- | --- |
| M0 Repositori, API core, CI | built and tested | `scripts/test.sh` lulus |
| M1 Mesin keputusan | built and tested | 169 pemeriksaan lulus |
| M2 Include Pawn dan konfigurasi | built and tested | `scripts/pawn-check.sh` mengompilasi tiga mode |
| M3 Komponen open.mp | built and load tested | library termuat dan mengembalikan identitasnya |
| M3b Komponen open.mp i386 | built, belum dijalankan | `build-openmp.sh --32` lulus di CI |
| M4 Plugin SA-MP i386 | built, belum dimuat | `build-samp.sh` lulus di CI |
| M5 Integrasi gamemode | not started | radius dan gate HUD terpasang dan terukur |
| M6 Validasi beban | not started | 100 bot selama 60 menit tanpa flapping |

## M1 Mesin keputusan

- [x] Smoothing EWMA berbasis waktu
- [x] Skor atas ping, jitter, laju sync, dan packet loss, dengan redistribusi
      bobot saat loss tidak tersedia
- [x] Ambang masuk dan keluar dengan dead band
- [x] Dwell 3 detik turun, 10 detik naik, cooldown 5 detik
- [x] Warm-up 5 detik dan 5 sampel
- [x] Batas 6 perubahan per menit
- [x] Pacing HUD per kelas dengan re-anchor grid
- [x] Test: sehat, overload, lonjakan, dead band, cooldown, batas laju, pemulihan,
      pengaruh loss, kelas HUD, isolasi pemain, reset saat reconnect, hitung tier,
      tier paksa, kelas klien, default konfigurasi, penolakan konfigurasi
- [ ] Putar ulang trace produksi untuk kalibrasi ambang

## M2 Permukaan Pawn

- [x] `pawn/asbpp.inc` dengan 17 native, 5 stock, dan 3 mode kompilasi
- [x] `examples/asbpp.ini` mendokumentasikan semua kunci
- [x] `examples/gamemode_example.pwn` dengan streamer, callback tier, dan kelas HUD
- [x] `tests/pawn/compile_harness.pwn` dikompilasi oleh `scripts/pawn-check.sh`

## M3 Komponen open.mp

- [x] Terkompilasi terhadap open.mp-sdk `08cc69a` (server 1.6.7.3218) dengan
      `-Wall -Wextra`
- [x] `ComponentEntryPoint` diekspor; `tests/load_component.cpp` memuat library
      dan membaca nama, versi, serta UID melalui ABI SDK
- [x] `IPlayer::getPing()` dan statistik jaringan untuk loss
- [x] State dihapus saat disconnect
- [x] Log populasi berkala
- [x] Build i386 dengan `--32`
- [ ] Ganti UID sementara `0x4153425050500001` dengan UID dari
      `https://open.mp/uid`
- [ ] Pastikan pada server i386 berjalan bahwa 17 native ter-resolve
- [ ] Pastikan dua client dengan profil link berbeda mencapai tier berbeda

## M4 Plugin SA-MP

- [x] Terbangun sebagai shared object i386 terhadap SDK plugin
- [x] State dihapus setelah 60 detik tanpa paket
- [ ] Muat di server 0.3.7 dan pastikan konvensi `params[]`
- [ ] Samakan perilaku tier dengan M3 untuk client identik
- [ ] Terbitkan `ASBPP.so` dan `ASBPP.dll` untuk `plugins/`

## M5 Integrasi gamemode

- [ ] Terapkan budget melalui `Streamer_SetRadiusMultiplier` saat tier berubah
- [ ] Gate HUD tiga kelas pada gamemode contoh
- [ ] Ukur: client yang dibatasi menerima object dan penulisan TextDraw lebih
      sedikit per detik, client sehat tidak berubah
- [ ] Pastikan perubahan tier bertahan setelah streamer membangun ulang chunk

## M6 Validasi beban

- [ ] 100 bot pada tiga profil link
- [ ] 60 menit: tanpa flapping, memori stabil, delta CPU di bawah 2 % pada 100 pemain
- [ ] Perubahan tier diagregasi menjadi histogram pada `log_level=1`

## Risiko

| Risiko | Dampak | Mitigasi |
| --- | --- | --- |
| Sebagian build client melaporkan sync tidak konsisten | `sync_hz` menjadi derau | Bobot ternormalisasi; ping, jitter, dan loss tetap menentukan |
| `base_radius_m` berbeda dari radius streamer sebenarnya | Multiplier menghasilkan jarak yang salah | Didokumentasikan sebagai nilai wajib; M5 memverifikasi di server |
| Script mengabaikan budget | Tidak ada efek terlihat | M5 menyertakan integrasi yang berjalan, bukan hanya API |
| Penurunan tier dianggap lag | Pemain menilai tidak adil | Hanya radius dan refresh yang berubah; dwell dan batas laju membatasi frekuensi |
| Kedua adapter menyimpang | Perilaku berbeda per server | Kebijakan hanya berada di core |

## Versi

- `0.1.x`: core dan komponen 64-bit, tanpa integrasi
- `0.2.x`: packet loss, kelas HUD, adapter streamer, mode opsional, build i386
- `1.0.0`: default terkalibrasi dengan bukti 100 bot
