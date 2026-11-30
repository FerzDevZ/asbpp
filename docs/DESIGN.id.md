# Rancangan

## Masalah

open.mp dan SA-MP mengirim aliran entity dan laju RPC yang sama ke setiap
pemain. HP dengan koneksi padat dan PC dengan fiber menerima beban identik.
Server terus mengirim object yang tidak mampu dirender client lemah, dan client
tersebut berhenti mengirim paket sync tepat waktu.

Menurunkan jarak streaming global menghukum pemain bagus. Menambah object
menghukum yang lemah. Budget harus per pemain dan berubah saat pemain online.

```
CLIENT   SA-MP 0.3.7 stock (launcher PC / Android) - tidak diubah
   |        paket PlayerSync (~20/detik)
   v
PAWN     OnPlayerUpdate -> ASBPP_OnSyncPacket(id, ping)
         timer HUD      -> if (ASBPP_HUDDue(id)) draw()
         object         -> ASBPP_EffectiveDistance(id, jarak)
   |        1 sampel per paket
   v
CORE     skor -> histeresis -> tier -> {radius, object_hz, hud_hz}
```

## Batasan

| Batasan | Akibat |
| --- | --- |
| Client stock 0.3.7 | Tanpa mod client, tanpa RPC kustom, tanpa 0.3.DL, tanpa TXD |
| Satu script untuk open.mp dan SA-MP | Core C++ portabel, dua adapter tipis |
| Batas 2048/256 TextDraw ada di client | Hanya bisa mengatur laju, bukan menaikkan batas |
| Tidak ada metrik bandwidth | Pakai ping, jitter, dan laju sync yang terukur |
| Gameplay harus tetap adil | Hanya volume yang dibatasi, bukan kecepatan, damage, atau chat |

## Sinyal

| Sinyal | Sumber | Arti |
| --- | --- | --- |
| `ping_ms` | ping server (open.mp) atau `GetPlayerPing` (Pawn) | Kepadatan link dan perangkat |
| `jitter_ms` | EWMA perubahan ping | Memisahkan "lambat tapi stabil" dari "naik-turun" |
| `sync_hz` | paket sync diterima per detik | Client tertinggal: frame drop, panas, CPU |
| `client class` | opsional di config | Jangan ditebak dari nama; isi `client_penalty` bila perlu |

Tidak dipakai: ACK object (tidak diekspos), FPS (tidak dikirim), estimasi
bandwidth (tidak andal). Tiga sinyal cukup untuk empat tier.

## Skor

```
ping_score   = clamp01((ping - ping_low) / (ping_high - ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 - sync_hz / reference_sync_hz)

skor = (w_ping*ping_score + w_jitter*jitter_score + w_sync*sync_score) / jumlah(w)
       + client_penalty
```

`reference_sync_hz` tetap 20, bukan target tier aktif. Kalau memakai target tier,
overload jadi tidak terlihat: tier turun, target turun, defisit terukur ikut
turun.

## State machine

```
skor >= 0.68 selama 3 dtk     skor >= 0.68 selama 3 dtk
HIGH --------------------> NORMAL --------------------> LOW
  ^                        |  ^
  | skor <= 0.35 selama 10 dtk |  | skor <= 0.35 selama 10 dtk
  +------------------------+  +------------------
              satu langkah per perubahan, jeda minimal 5 detik
```

| Aturan | Alasan |
| --- | --- |
| Satu tier per perubahan | Tidak ada lompatan HIGH ke MINIMAL |
| Dead band 0.35..0.68 | Mencegah perubahan bolak-balik |
| Turun 3 dtk, naik 10 dtk | Kabar buruk cepat dipercaya, kabar baik harus dibuktikan |
| Cooldown 5 dtk | Satu perubahan sempat berlaku sebelum dinilai lagi |
| EWMA tau 1.5 dtk | Lonjakan 900 ms sekali tidak menurunkan tier |
| No-op di tier 0 dan 3 | Tidak ada pekerjaan berulang di batas |
| Jendela pertama hanya baseline | Detik awal koneksi bukan pengukuran |

## Tier

| Tier | Radius | Object Hz | HUD Hz |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 8 | 4 |
| 1 LOW | 100 m | 12 | 6 |
| 2 NORMAL | 150 m | 20 | 10 |
| 3 HIGH | 250 m | 30 | 20 |

Nilai di atas hanya default; semuanya dibaca dari `asbpp.ini`.

## Yang dilakukan script dengan hasilnya

- Object: `ASBPP_EffectiveDistance(playerid, dasar)` membatasi jarak tiap object
  dinamis sesuai budget pemain.
- HUD: `ASBPP_HUDDue(playerid)` bernilai true maksimal `hud_hz` kali per detik.
  Bungkus setiap penulisan TextDraw dengan fungsi ini.
- Tidak ada yang lain. Chat, dialog, command, damage, dan pergerakan tidak
  pernah dibatasi.

## Adapter per platform

| | Komponen open.mp | Plugin SA-MP |
| --- | --- | --- |
| ID pemain | `IPlayer::getID()` | parameter native |
| Ping | `IPlayer::getPing()` | `GetPlayerPing` dari include |
| Laju sync | penghitung paket di `FeedPacket` | penghitung paket di `n_OnSyncPacket` |
| Umur state | event connect/disconnect | dibuat saat paket pertama |
| Native | `SCRIPT_API` + `pawn_natives::AmxLoad` | `amx_Register` |

Tanpa hook: tanpa RakNet, tanpa intersepsi `amx_Register`, tanpa timer per
pemain. Plugin tetap aman berdampingan dengan plugin lain dan dengan semua
versi client stock. Harganya satu baris wajib di `OnPlayerUpdate`.

State disimpan di `std::unordered_map` per ID pemain. Player extension sedikit
lebih murah, tetapi menambah UID dan permukaan lifecycle tanpa keuntungan
terukur pada 1000 pemain.

## Mode kegagalan

| Gejala | Penyebab | Perbaikan |
| --- | --- | --- |
| Semua pemain turun ke MINIMAL setelah tick tersendat | Laju sync diukur pada jendela kurang dari 1 detik | Pakai jendela 1 detik; adapter hanya ekstrapolasi di dalam jendela |
| Tier berubah tiap beberapa detik | Dwell atau cooldown diisi 0 | Validasi config menolak `exit >= enter` |
| HUD hanya update sekali per detik | `ASBPP_HUDDue` dipanggil dari timer 1 detik padahal `hud_hz` 10 | Panggil dari timer frame |
| Object masih muncul di radius lama | Streamer memakai jarak global sendiri | Masukkan `ASBPP_EffectiveDistance` ke streamer |
| Error 19 saat start | Native tidak ditemukan | Pasang `ASBPP.so` di `components/` (open.mp) atau `plugins/` (SA-MP) |

## Bukan tujuan

- Menaikkan batas engine. 2048 TextDraw global / 256 per pemain dan 1000 object
  ditentukan client.
- Anti-cheat sisi client atau attestation launcher. Client-nya stock.
- Menggantikan streamer. ASBPP memberi budget; streamer native C++ yang
  memakainya langsung adalah proyek terpisah.
- Voice, model kustom, seni HUD kustom.

## Verifikasi

- `src/core` tanpa SDK, clock, dan I/O: 140 pemeriksaan deterministik di
  `tests/main.cpp`.
- Komponen: dibangun dengan open.mp-sdk 08cc69a memakai `-Wall -Wextra`, dan
  `tests/load_component.cpp` membuka .so dengan dlopen, memanggil
  `ComponentEntryPoint`, lalu membaca nama/versi/UID seperti server.
- Plugin dan perilaku di server: checklist manual per milestone di `PLAN.id.md`.
