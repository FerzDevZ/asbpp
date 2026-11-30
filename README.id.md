# ASBPP

Budget streaming per pemain untuk server open.mp dan SA-MP 0.3.7.

Semua pemain memakai client stock 0.3.7 yang sama, jadi server harus menentukan
berapa banyak yang dikirim ke tiap orang. ASBPP menilai kualitas koneksi dari
ping, jitter, dan laju paket sync yang benar-benar diterima dari client, lalu
memilih satu dari empat tingkat budget: radius streaming, laju update object,
dan laju refresh HUD.

```
ping + jitter + laju sync  ->  skor  ->  tier 0..3  ->  radius / object_hz / hud_hz
```

Tanpa patch client, tanpa launcher, tanpa 0.3.DL, tanpa TXD kustom. Semua di
sisi server.

## Status

| Bagian | Kondisi |
| --- | --- |
| Mesin keputusan + konfigurasi | sudah dibangun, 140 unit test hijau |
| Include Pawn | lengkap, cek `pawncc` belum |
| Komponen open.mp (`build/ASBPP.so`) | sudah dibangun dengan SDK 1.6.7, entry point lolos uji muat |
| Plugin SA-MP 0.3.7 | kode lengkap, build SDK belum (M4) |
| Penegakan di server | baru contoh gamemode (M5) |
| Validasi 100 bot | belum (M6) |

## Pasang di open.mp

```bash
./scripts/build-openmp.sh          # hasil: build/ASBPP.so
cp build/ASBPP.so /path/to/server/components/
cp examples/asbpp.ini /path/to/server/
```

Log server akan menampilkan `[ASBPP] loaded, enabled=1, start_tier=normal`.

## Pasang di SA-MP 0.3.7

Build plugin dengan SDK plugin SA-MP, taruh `ASBPP.so` di `plugins/`, tambahkan
ke `server.cfg`. Belum diuji build; lihat `docs/PLAN.id.md` M4.

## Cara pakai

Satu baris di gamemode untuk mengirim sampel:

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}
```

Batasi penulisan HUD:

```pawn
if (!ASBPP_HUDDue(playerid)) return 0;
UpdateSpeedo(playerid);
```

Batasi jarak object:

```pawn
CreateDynamicObject(model, x, y, z, 0.0, 0.0, 0.0, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

Daftar native lengkap: `docs/API.id.md`. Contoh utuh: `examples/gamemode_example.pwn`.

## Tingkat (tier)

| Tier | Radius | Object Hz | HUD Hz | Client |
| --- | --- | --- | --- | --- |
| 0 | 60 m | 8 | 4 | HP, paket hilang banyak |
| 1 | 100 m | 12 | 6 | HP rata-rata |
| 2 | 150 m | 20 | 10 | default |
| 3 | 250 m | 30 | 20 | PC, ping rendah |

Skor di atas 0.68 selama 3 detik menurunkan satu tier. Skor di bawah 0.35
selama 10 detik menaikkan satu tier. Maksimal satu perubahan per 5 detik. Semua
ambang dan laju diatur di `asbpp.ini`.

## Build dan uji

```bash
./scripts/test.sh                  # core + 140 test, tanpa dependensi
./scripts/build-openmp.sh          # komponen, SDK diunduh ke .deps/
```

Hasil ukur: 600 ribu sampel (1000 pemain, 600 detik simulasi) dalam 21 ms,
0.03 us per sampel.

## Dokumen

- `docs/DESIGN.id.md` - sinyal, skor, state machine, batas, mode kegagalan
- `docs/API.id.md` - referensi native
- `docs/PLAN.id.md` - milestone dan sisa pekerjaan
- Versi Inggris: `README.md`, `docs/*.md`

## Batas

ASBPP tidak bisa menaikkan batas engine (2048 TextDraw global, 256 per pemain,
1000 object). Itu ditentukan client. Yang bisa dilakukan: mencegah server
membuang jatah tersebut untuk pemain yang tidak mampu merendernya.

## Lisensi

MIT, lihat `LICENSE`.
