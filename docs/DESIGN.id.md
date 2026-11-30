# Rancangan

[English](DESIGN.md) | Bahasa Indonesia

## Masalah

open.mp dan SA-MP mengirim aliran entity dan laju RPC yang sama kepada setiap
pemain. Perangkat pada koneksi padat menerima beban yang identik dengan PC pada
jaringan fiber, client tidak mampu merender seluruh data, dan paket sync datang
terlambat. Radius streaming global tidak dapat menyelesaikannya: menurunkannya
merugikan pemain dengan koneksi baik, menaikkannya merugikan pemain dengan
koneksi lemah. Budget harus per pemain dan berubah selama pemain terhubung.

## Batasan

| Batasan | Konsekuensi |
| --- | --- |
| Client berupa build stock 0.3.7 | Tidak ada modifikasi client, RPC kustom, 0.3.DL, atau TXD |
| Satu basis kode untuk open.mp dan SA-MP | Kebijakan ditulis dalam C++17 portabel, dua adapter |
| Server berjalan 32-bit | Komponen dan plugin dibangun dengan `-m32` |
| Object bersifat global, dibuat sekali untuk semua pemain | Budget diterapkan sebagai multiplier radius streamer per pemain |
| Streamer tidak memiliki laju pembaruan per pemain | Tier hanya mengatur radius dan laju HUD |
| Batas TextDraw (2048 global, 256 per pemain) berada di client | Hanya laju penulisan yang dapat dikendalikan |
| Gameplay tidak boleh berubah | Hanya volume yang dibatasi, bukan kecepatan, damage, chat, atau command |

## Alur data

```
client (stock 0.3.7)
  |  paket PlayerSync, sekitar 20 per detik
  v
Pawn
  |  OnPlayerUpdate  -> ASBPP_OnSyncPacket(playerid, ping)
  |  timer 1 detik   -> ASBPP_Sample(playerid, ping, loss)
  |                  -> ASBPP_CheckTierChange(playerid)
  |  perubahan tier  -> ASBPP_ApplyStreamerBudget(playerid)
  |  timer HUD       -> ASBPP_HUDDueClass(playerid, class)
  v
engine
  |  skor -> histeresis -> tier -> {radius, hud_hz}
```

## Sinyal

| Sinyal | Sumber | Interpretasi |
| --- | --- | --- |
| `ping_ms` | `IPlayer::getPing()` pada open.mp, `GetPlayerPing` pada SA-MP | Kepadatan link dan perangkat |
| `jitter_ms` | EWMA selisih antar sampel ping | Memisahkan koneksi lambat yang stabil dari yang tidak stabil |
| `sync_hz` | Paket sync yang diterima pada jendela satu detik | Client tertinggal |
| `loss_pct` | Statistik jaringan pada open.mp, dikirim script pada SA-MP | Kehilangan paket yang tidak terlihat dari ping |

Tidak dipakai: acknowledgement object (tidak diekspos), frame rate (tidak
dikirim), estimasi bandwidth (tidak andal pada lapisan ini).

## Perhitungan skor

```
ping_score   = clamp01((ping - ping_low) / (ping_high - ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 - sync_hz / reference_sync_hz)
loss_score   = clamp01(loss_pct / loss_high_pct)

skor = (w_ping*ping_score + w_jitter*jitter_score + w_sync*sync_score
        + w_loss*loss_score) / jumlah(bobot aktif) + client_penalty
```

Apabila packet loss tidak tersedia, `w_loss` dikeluarkan dari penyebut, bukan
dihitung nol, sehingga bobot sinyal lain tetap sebanding.

`reference_sync_hz` bernilai tetap (default 20), bukan target tier aktif. Memakai
target tier aktif akan menyembunyikan kondisi yang menyebabkan penurunan tier.

## Pemilihan tier

| Aturan | Nilai | Alasan |
| --- | --- | --- |
| Ambang penurunan | skor >= 0.68 | Hanya bereaksi pada overload berkelanjutan |
| Ambang kenaikan | skor <= 0.35 | Menuntut input yang jelas sehat |
| Dwell penurunan | 3 detik | Satu detik buruk bukan tren |
| Dwell kenaikan | 10 detik | Pemulihan harus terbukti |
| Cooldown perubahan | 5 detik | Perubahan sebelumnya sempat berlaku |
| Ukuran langkah | 1 tier | Tidak ada transisi langsung antar ekstrem |
| Dead band | 0.35 sampai 0.68 | Mencegah osilasi antar dua tier |
| Smoothing | EWMA, tau = 1.5 detik | Lonjakan tunggal tidak menurunkan tier |
| Warm-up | 5 detik dan 5 sampel | Sampel awal belum dapat dipercaya |
| Batas laju | 6 perubahan per menit | Membatasi flapping pada link bermasalah |

```
skor >= 0.68 selama 3 dtk      skor >= 0.68 selama 3 dtk
HIGH ---------------------> NORMAL ---------------------> LOW
  ^                         |  ^
  | skor <= 0.35 selama 10 dtk |  skor <= 0.35 selama 10 dtk
  +-------------------------+  +-------------------------
```

## Tier

| Tier | Radius | HUD Hz | Multiplier pada base 300 m |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 4 | 0.20 |
| 1 LOW | 100 m | 6 | 0.33 |
| 2 NORMAL | 150 m | 10 | 0.50 |
| 3 HIGH | 250 m | 20 | 0.83 |

Nilai di atas adalah default dan dibaca dari `asbpp.ini`. Multiplier dihitung
sebagai `radius / streamer.base_radius_m`, dibatasi 0.05..1.0.

## Kelas HUD

| Kelas | Laju | Isi umum |
| --- | --- | --- |
| CRITICAL | 2x laju tier | health, armour, hunger, thirst, stamina |
| NORMAL | 1x laju tier | speedometer, panel utama |
| COSMETIC | 0.5x laju tier | GPS, label dekoratif |

Pada tier 0 hasilnya 8 Hz untuk vital dan 2 Hz untuk dekorasi, bukan satu laju
yang memotong semuanya. Setiap kelas memiliki clock sendiri sehingga kelas lambat
tidak menunda kelas kritis.

## Titik penegakan

- Radius: `ASBPP_ApplyStreamerBudget(playerid)` memanggil
  `Streamer_SetRadiusMultiplier` untuk tipe object, pickup, checkpoint, race
  checkpoint, map icon, 3D label, dan actor. Area dikecualikan karena membungkus
  posisi, bukan jarak gambar.
- HUD: `ASBPP_HUDDueClass(playerid, class)`, satu flag per kelas per pemain.
- Chat, dialog, command, damage, dan pergerakan tidak pernah terpengaruh.

## Adapter

| Aspek | Komponen open.mp | Plugin SA-MP |
| --- | --- | --- |
| Identitas pemain | `IPlayer::getID()` | parameter native |
| Ping | `IPlayer::getPing()` | `GetPlayerPing` dari include |
| Packet loss | statistik jaringan | nilai yang dikirim ke `ASBPP_Sample` |
| Laju sync | penghitung paket di `FeedPacket` | penghitung paket di `n_OnSyncPacket` |
| Umur state | event connect dan disconnect | paket pertama, dihapus setelah 60 detik tanpa paket |
| Registrasi native | `SCRIPT_API` dan `pawn_natives::AmxLoad` | `amx_Register` |

Kedua adapter tidak memasang hook: tanpa intersepsi RakNet, tanpa trampolin
`amx_Register`, tanpa timer per pemain.

## Mode kegagalan

| Gejala | Penyebab | Koreksi |
| --- | --- | --- |
| Semua pemain turun ke MINIMAL setelah tick tersendat | Laju sync diukur pada jendela kurang dari satu detik | Pertahankan jendela satu detik |
| Tier berubah tiap beberapa detik | Dwell atau cooldown diatur nol | Validasi menolak `exit >= enter`; pakai default |
| HUD hanya diperbarui sekali per detik | `ASBPP_HUDDue` dipanggil dari timer satu detik | Panggil dari timer frame |
| Radius tidak berubah | `base_radius_m` berbeda dari radius saat object dibuat | Samakan dengan nilai `Streamer_SetRadius` |
| Script gagal dimuat tanpa plugin | Mode opsional belum diaktifkan | Kompilasi dengan `#define ASBPP_OPTIONAL` |
| Slot pemain baru mewarisi tier lama | Disconnect tidak dilaporkan | Panggil `ASBPP_OnPlayerDisconnect`; plugin juga menghapus slot yang diam 60 detik |

## Bukan tujuan

- Menaikkan batas engine. Batas 2048 dan 256 TextDraw serta 1000 object
  ditentukan client.
- Laju pembaruan object per pemain. API tersebut tidak ada di streamer.
- Anti-cheat sisi client atau attestation launcher.
- Menggantikan streamer.

## Verifikasi

- Engine: 169 pemeriksaan deterministik pada `tests/main.cpp`; tanpa SDK, clock,
  maupun I/O.
- Include: `scripts/pawn-check.sh` mengompilasi `tests/pawn/compile_harness.pwn`
  dengan pawncc 3.10.11 pada mode default, `ASBPP_OPTIONAL`, dan
  `ASBPP_USE_STREAMER`.
- Komponen: dibangun terhadap open.mp-sdk `08cc69a` (server 1.6.7.3218) untuk
  x86_64 dan i386; `tests/load_component.cpp` memuat library 64-bit melalui ABI.
- Plugin: dibangun sebagai shared object i386; belum dimuat di server berjalan.
