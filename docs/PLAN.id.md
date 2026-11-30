# Rencana

Satu repositori, satu engine, dua adapter. Milestone dianggap selesai hanya
kalau kriteria keluarnya terbukti, bukan saat kodenya selesai ditulis.

## Status

| # | Milestone | Kondisi | Kriteria keluar |
| --- | --- | --- | --- |
| M0 | Repo, API core, docs, CI | selesai | `scripts/test.sh` hijau |
| M1 | Mesin keputusan | selesai | 140 pemeriksaan hijau, 0.03 us/sampel |
| M2 | Include Pawn dan config | selesai | include lengkap, `asbpp.ini` diuji parser |
| M3 | Komponen open.mp | build selesai | .so termuat, entry point mengembalikan identitas |
| M4 | Plugin SA-MP | kode selesai | plugin build dan termuat di 0.3.7 |
| M5 | Contoh penegakan | sebagian | radius dan gate HUD terpasang di gamemode |
| M6 | Validasi beban | belum | 100 bot, 60 menit, tanpa flapping |

## M1 - engine (selesai)

- [x] EWMA berbasis waktu
- [x] Skor dengan bobot ternormalisasi dan `client_penalty`
- [x] Ambang masuk/keluar, dead band
- [x] Dwell 3 detik turun, 10 detik naik, cooldown 5 detik
- [x] Satu tier per perubahan, no-op di batas
- [x] Pacing HUD dengan re-anchor grid
- [x] Test: sehat, overload, lonjakan, dead band, cooldown, pemulihan, laju HUD,
      lifecycle, paksa tier, default config, penolakan config
- [x] Benchmark mikro di binary test

Terbuka: rekam trace ping/sync produksi untuk kalibrasi ambang.

## M2 - permukaan Pawn (selesai)

- [x] `pawn/asbpp.inc`, 10 native dan 3 stock
- [x] `examples/asbpp.ini` dengan semua kunci terdokumentasi
- [x] `examples/gamemode_example.pwn`

Terbuka: kompilasi contoh dengan `pawncc` di CI.

## M3 - komponen open.mp

Selesai:

- [x] Kompilasi bersih terhadap open.mp-sdk 08cc69a, server 1.6.7.3218
- [x] `ComponentEntryPoint` diekspor; `tests/load_component.cpp` memuat .so dan
      membaca nama/versi/UID lewat ABI SDK asli
- [x] `IPlayer::getPing()` sebagai sumber ping utama
- [x] State ditambah saat connect, dihapus saat disconnect
- [x] `ASBPP_ReloadConfig` membaca ulang `asbpp.ini`

Terbuka:

- [ ] Ganti UID sementara (`0x4153425050500001`) dengan UID dari
      <https://open.mp/uid>
- [ ] Jalankan di server nyata dan pastikan 10 native ter-resolve di script
- [ ] Dua client dengan profil link berbeda berakhir di tier berbeda

## M4 - plugin SA-MP

- [ ] Build dengan SDK plugin SA-MP
- [ ] Pastikan konvensi `params[]` dan nilai kembali di server nyata
- [ ] Hapus state setelah 60 detik tanpa paket
- [ ] Perilaku tier sama dengan M3 untuk client identik
- [ ] Rilis sebagai `ASBPP.so` / `ASBPP.dll` di `plugins/`

## M5 - penegakan

- [ ] Clamp per object untuk streamer Incognito
- [ ] Gate timer HUD di gamemode contoh
- [ ] Ukur: client yang dibatasi menunjukkan object dan penulisan TextDraw lebih
      sedikit per detik; client sehat tidak berubah

## M6 - validasi

- [ ] 100 bot di tiga profil link (bagus, mobile, buruk)
- [ ] 60 menit: tanpa flapping, memori datar, delta CPU di bawah 2 % pada 100 pemain
- [ ] Kumpulkan perubahan tier jadi histogram pada `log_level=1`

## Risiko

| Risiko | Dampak | Mitigasi |
| --- | --- | --- |
| Sebagian build client melaporkan sync dengan buruk | `sync_hz` tidak andal | Bobot ternormalisasi; ping dan jitter tetap menentukan |
| Script mengabaikan budget | Tidak ada efek | M5 mengirim integrasi yang jalan, bukan hanya API |
| Pemain menganggap turun tier sebagai lag | Terasa tidak adil | Hanya radius dan refresh yang berubah; dwell dan cooldown membatasi frekuensi |
| Kedua adapter menyimpang | Perilaku beda per server | Kebijakan hanya ada di core |

## Versi

- `0.1.x` - core, dua adapter, tanpa penegakan
- `0.2.x` - contoh penegakan, statistik, reload
- `1.0.0` - default terkalibrasi plus bukti 100 bot
