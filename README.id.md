# ASBPP

[English](README.md) | Bahasa Indonesia

Budget streaming per pemain untuk server open.mp dan SA-MP 0.3.7.

## Tujuan

Seluruh pemain memakai client stock 0.3.7 yang sama, sehingga server menentukan
sendiri berapa banyak data yang dikirim ke setiap pemain. ASBPP menilai setiap
koneksi berdasarkan ping, jitter, packet loss, dan laju paket sync yang benar-
benar diterima, lalu memilih satu dari empat tier. Tier menentukan radius
streaming pemain, yang diterapkan sebagai multiplier untuk streamer Incognito,
serta laju pembaruan HUD.

Seluruh proses berjalan di sisi server. Tidak diperlukan patch client, launcher
kustom, model 0.3.DL, maupun TXD kustom.

## Status

| Bagian | Status | Bukti |
| --- | --- | --- |
| Mesin keputusan dan konfigurasi | built and tested | `./scripts/test.sh` (169 pemeriksaan) |
| Include Pawn, tiga mode | built and tested | `./scripts/pawn-check.sh` |
| Komponen open.mp, x86_64 | built and load tested | `./scripts/build-openmp.sh` |
| Komponen open.mp, i386 (build server) | built, belum dijalankan | `./scripts/build-openmp.sh --32` |
| Plugin SA-MP, i386 | built, belum dimuat di server | `./scripts/build-samp.sh` |
| Adapter streamer | kode selesai, belum diukur di server | milestone M5 |
| Validasi dalam server dan beban | not started | milestone M6 |

Setiap baris berstatus built dihasilkan oleh perintah pada kolom bukti, dan
perintah tersebut dijalankan di CI pada setiap push.

## Persyaratan

- open.mp 1.6.x (32-bit) atau SA-MP 0.3.7.
- Streaming object melalui Incognito streamer 2.9.x bila adapter streamer
  dipakai.
- g++ dengan dukungan 32-bit (`g++-multilib` pada Debian/Ubuntu) untuk build
  i386.
- Client 0.3.7 jenis apa pun. Tidak ada client khusus.

## Pemasangan di open.mp (32-bit)

```bash
./scripts/build-openmp.sh --32
cp build/ASBPP.so     /path/to/server/components/
cp examples/asbpp.ini /path/to/server/
```

Log saat start-up:

```
[ASBPP] loaded, enabled=1, start_tier=normal, base_radius=300
[ASBPP] players=35 minimal=2 low=9 normal=20 high=4        (tiap 30 detik)
```

## Pemasangan di SA-MP 0.3.7

```bash
./scripts/build-samp.sh
cp build/ASBPP.so /path/to/server/plugins/
```

Daftarkan plugin pada `server.cfg`. Plugin membaca `asbpp.ini` dari working
directory proses server.

## Penggunaan

Sampler, reaksi perubahan tier, dan gate HUD. Contoh utuh tersedia di
`examples/gamemode_example.pwn`.

```pawn
#define ASBPP_USE_STREAMER
#include <streamer>
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

// Pemain yang diam jarang mengirim update; ambil sampel tiap detik juga.
public AsbppTick(playerid)
{
    ASBPP_Sample(playerid, GetPlayerPing(playerid), -1.0);
    ASBPP_CheckTierChange(playerid);
    return 1;
}

public OnASBPPTierChange(playerid, oldtier, newtier)
{
    ASBPP_ApplyStreamerBudget(playerid);
    return 1;
}

public HudTick(playerid)
{
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_CRITICAL)) DrawVitals(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_NORMAL))   DrawSpeedo(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_COSMETIC)) DrawGps(playerid);
    return 1;
}
```

Apabila plugin mungkin tidak terpasang, kompilasi dengan `#define ASBPP_OPTIONAL`:
setiap native diganti stock yang mengembalikan tier 3 dan radius besar, sehingga
script tetap dapat dimuat.

Daftar native lengkap: `docs/API.id.md`.

## Tier

| Tier | Radius | HUD Hz | Profil client |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 4 | seluler, banyak paket hilang |
| 1 LOW | 100 m | 6 | seluler, koneksi sedang |
| 2 NORMAL | 150 m | 10 | default |
| 3 HIGH | 250 m | 20 | PC, ping rendah |

Skor di atas 0.68 selama 3 detik menurunkan tier satu langkah; di bawah 0.35
selama 10 detik menaikkannya. Maksimal satu perubahan per 5 detik, enam per
menit, dan tidak ada perubahan pada 5 detik pertama setelah connect.

Tidak ada laju pembaruan object per pemain: streamer hanya menyediakan radius
multiplier, dan itulah yang dikendalikan tier.

## Konfigurasi

`examples/asbpp.ini` memuat seluruh kunci: ambang dan bobot sinyal, durasi dwell,
warm-up, batas perubahan, radius dan laju HUD per tier, serta base radius yang
dipakai streamer. Berkas yang tidak valid ditolak seluruhnya dan nilai
sebelumnya tetap berlaku.

## Build dan pengujian

```bash
./scripts/test.sh              # core dan 169 pemeriksaan
./scripts/build-openmp.sh      # komponen x86_64 + uji muat ABI
./scripts/build-openmp.sh --32 # komponen i386 (tidak dieksekusi di sini)
./scripts/build-samp.sh        # plugin i386
./scripts/pawn-check.sh        # include pada mode default, optional, streamer
```

## Dokumen

| Dokumen | Isi |
| --- | --- |
| `docs/DESIGN.id.md` | sinyal, skor, aturan tier, batas, mode kegagalan |
| `docs/API.id.md` | referensi native dan integrasi |
| `docs/PLAN.id.md` | milestone, sisa pekerjaan, risiko |
| `README.md` | versi Inggris dari dokumen ini |

## Batas

ASBPP tidak dapat menaikkan batas engine: 2048 TextDraw global, 256 per pemain,
dan 1000 object. Batas tersebut ditentukan client. Yang dapat dilakukan adalah
mencegah server membebani client melebihi kemampuannya.

## Lisensi

MIT. Lihat `LICENSE`.
