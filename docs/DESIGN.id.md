# Rancangan

[English](DESIGN.md) | Bahasa Indonesia

## Masalah

open.mp dan SA-MP mengirim aliran entity dan laju RPC yang sama kepada setiap
pemain. Perangkat pada koneksi padat menerima beban yang identik dengan PC pada
jaringan fiber, sehingga client tidak mampu merender atau mengonfirmasi seluruh
data dan paket sync mulai datang terlambat. Jarak streaming global tidak dapat
menyelesaikan masalah ini: menurunkannya merugikan pemain dengan koneksi baik,
menaikkannya merugikan pemain dengan koneksi lemah. Budget harus bersifat per
pemain dan berubah selama pemain tersebut terhubung.

## Ruang lingkup dan batasan

| Batasan | Konsekuensi |
| --- | --- |
| Client berupa build stock 0.3.7 | Tidak ada modifikasi client, RPC kustom, 0.3.DL, atau TXD |
| Satu basis kode untuk open.mp dan SA-MP | Kebijakan ditulis dalam C++17 portabel, dua adapter |
| Batas TextDraw (2048 global, 256 per pemain) berada di sisi client | Hanya laju penulisan yang dapat dikendalikan |
| Tidak ada telemetri bandwidth atau frame rate dari client | Skor memakai ping, jitter, dan laju sync terukur |
| Gameplay tidak boleh berubah | Hanya volume yang dibatasi, bukan kecepatan, damage, chat, atau command |

## Alur data

```
client (stock 0.3.7)
  |  paket PlayerSync, sekitar 20 per detik
  v
Pawn
  |  OnPlayerUpdate -> ASBPP_OnSyncPacket(playerid, ping)
  |  timer HUD      -> ASBPP_HUDDue(playerid)
  |  pembuatan object -> ASBPP_EffectiveDistance(playerid, jarak)
  v
engine
  |  skor -> histeresis -> tier -> {radius, object_hz, hud_hz}
```

## Sinyal

| Sinyal | Sumber | Interpretasi |
| --- | --- | --- |
| `ping_ms` | `IPlayer::getPing()` pada open.mp, `GetPlayerPing` pada SA-MP | Kepadatan link dan perangkat |
| `jitter_ms` | EWMA selisih antar sampel ping | Memisahkan koneksi lambat yang stabil dari koneksi tidak stabil |
| `sync_hz` | Paket sync yang diterima pada jendela satu detik | Client tertinggal: frame drop, throttling termal, beban CPU |

Nilai yang tidak dipakai: acknowledgement object (tidak diekspos ke server),
frame rate (tidak dikirim), estimasi bandwidth (tidak andal pada lapisan ini).
Ketiga sinyal cukup untuk kebijakan empat tier; input tambahan tidak dapat
diverifikasi terhadap client stock.

## Perhitungan skor

Setiap input dinormalisasi ke rentang 0..1, kemudian digabungkan:

```
ping_score   = clamp01((ping - ping_low) / (ping_high - ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 - sync_hz / reference_sync_hz)

skor = (w_ping * ping_score + w_jitter * jitter_score + w_sync * sync_score) / jumlah(w)
       + client_penalty
```

`reference_sync_hz` bernilai tetap (default 20) dan bukan target tier aktif.
Apabila memakai target tier aktif, kondisi yang menyebabkan penurunan tier
menjadi tidak terlihat: tier turun, target turun, dan defisit terukur ikut
mengecil.

## Pemilihan tier

| Aturan | Nilai | Alasan |
| --- | --- | --- |
| Ambang penurunan | skor >= 0.68 | Hanya bereaksi pada overload yang berlangsung |
| Ambang kenaikan | skor <= 0.35 | Menuntut input yang jelas sehat |
| Dwell penurunan | 3 detik | Satu detik buruk bukan tren |
| Dwell kenaikan | 10 detik | Pemulihan harus terbukti |
| Cooldown perubahan | 5 detik | Perubahan sebelumnya sempat berlaku sebelum dinilai ulang |
| Ukuran langkah | 1 tier | Tidak ada transisi langsung antar ekstrem |
| Dead band | 0.35 sampai 0.68 | Mencegah osilasi antar dua tier |
| Smoothing | EWMA, tau = 1.5 detik | Lonjakan 900 ms sekali tidak menurunkan tier |

```
skor >= 0.68 selama 3 dtk      skor >= 0.68 selama 3 dtk
HIGH ---------------------> NORMAL ---------------------> LOW
  ^                         |  ^
  | skor <= 0.35 selama 10 dtk |  skor <= 0.35 selama 10 dtk
  +-------------------------+  +-------------------------
```

Pemain yang sudah berada di tier 0 atau tier 3 tetap di posisinya: perbandingan
tidak terpenuhi dan akumulator dwell berhenti bertambah.

## Tier

| Tier | Radius | Object Hz | HUD Hz | Profil client |
| --- | --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 8 | 4 | perangkat seluler, banyak paket hilang |
| 1 LOW | 100 m | 12 | 6 | perangkat seluler, koneksi sedang |
| 2 NORMAL | 150 m | 20 | 10 | default |
| 3 HIGH | 250 m | 30 | 20 | PC, ping rendah |

Nilai di atas adalah default. Seluruh nilai dibaca dari `asbpp.ini` pada saat
start-up dan pada pemanggilan `ASBPP_ReloadConfig`.

## Titik penegakan

- Object: `ASBPP_EffectiveDistance(playerid, dasar)` mengembalikan nilai terkecil
  antara jarak yang diminta dan radius pemain. Fungsi ini dipakai pada saat
  object dibuat, sehingga streamer tidak pernah menerima jarak di atas budget.
- HUD: `ASBPP_HUDDue(playerid)` bernilai true maksimal `hud_hz` kali per detik
  untuk pemain tersebut. Setiap penulisan TextDraw diharapkan berada di balik
  fungsi ini.
- Chat, dialog, command, damage, dan pergerakan berada di luar lingkup budget dan
  tidak pernah terpengaruh.

## Adapter per platform

| Aspek | Komponen open.mp | Plugin SA-MP |
| --- | --- | --- |
| Identitas pemain | `IPlayer::getID()` | parameter native |
| Ping | `IPlayer::getPing()` | `GetPlayerPing` dari include |
| Laju sync | penghitung paket di `FeedPacket` | penghitung paket di `n_OnSyncPacket` |
| Umur state | dibuat saat connect, dihapus saat disconnect | dibuat saat paket pertama |
| Registrasi native | `SCRIPT_API` dan `pawn_natives::AmxLoad` | `amx_Register` |

Kedua adapter tidak memasang hook: tanpa intersepsi RakNet, tanpa trampolin
`amx_Register`, tanpa timer per pemain. Dengan demikian plugin tetap kompatibel
dengan plugin lain dan dengan setiap build client stock. Konsekuensinya adalah
satu pemanggilan wajib di `OnPlayerUpdate`.

State disimpan dalam hash map dengan kunci identitas pemain. Player extension
akan menghemat satu pencarian per paket, tetapi menambah UID dan permukaan
lifecycle tanpa manfaat terukur pada 1000 pemain.

## Mode kegagalan

| Gejala | Penyebab | Koreksi |
| --- | --- | --- |
| Seluruh pemain turun ke MINIMAL setelah tick tersendat | Laju sync diukur pada jendela kurang dari satu detik | Pertahankan jendela satu detik; adapter hanya melakukan ekstrapolasi di dalam jendela |
| Tier berubah setiap beberapa detik | Dwell atau cooldown diatur nol | Validasi konfigurasi menolak `exit >= enter`; pertahankan nilai default |
| HUD hanya diperbarui sekali per detik | `ASBPP_HUDDue` dipanggil dari timer satu detik padahal `hud_hz` bernilai 10 | Panggil dari timer frame |
| Object masih muncul pada radius lama | Streamer memakai jarak global miliknya sendiri | Berikan `ASBPP_EffectiveDistance` kepada streamer |
| Error 19 saat start-up | Native tidak ditemukan | Pasang `ASBPP.so` di `components/` atau `plugins/` |

## Bukan tujuan

- Menaikkan batas engine. Batas 2048 TextDraw global, 256 per pemain, dan 1000
  object ditentukan oleh client.
- Anti-cheat sisi client atau attestation launcher. Client yang dipakai adalah
  build stock dan tidak dapat diperluas.
- Menggantikan streamer. ASBPP menyediakan budget; streamer yang memakainya
  secara langsung merupakan proyek terpisah.
- Voice, model kustom, dan seni HUD kustom, yang seluruhnya memerlukan perubahan
  pada client.

## Verifikasi

- Engine tidak bergantung pada SDK, clock, maupun I/O: 140 pemeriksaan
  deterministik pada `tests/main.cpp`.
- Komponen dibangun terhadap open.mp-sdk `08cc69a` (server 1.6.7.3218) dengan
  `-Wall -Wextra`. `tests/load_component.cpp` kemudian memuat library tersebut,
  memanggil `ComponentEntryPoint`, dan membaca identitasnya melalui ABI SDK.
- Perilaku plugin dan perilaku di server tercatat sebagai pekerjaan terbuka pada
  `PLAN.id.md`.
