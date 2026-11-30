# API Pawn

[English](API.md) | Bahasa Indonesia

Nama dan perilaku sama pada open.mp dan SA-MP. Diperlukan `#include <asbpp>` serta
komponen atau plugin `ASBPP`.

## Konstanta

| Konstanta | Nilai |
| --- | --- |
| `ASBPP_TIER_MINIMAL` | 0 |
| `ASBPP_TIER_LOW` | 1 |
| `ASBPP_TIER_NORMAL` | 2 |
| `ASBPP_TIER_HIGH` | 3 |
| `ASBPP_HUD_CRITICAL` | 0 |
| `ASBPP_HUD_NORMAL` | 1 |
| `ASBPP_HUD_COSMETIC` | 2 |
| `ASBPP_CLIENT_UNKNOWN` | 0 |
| `ASBPP_CLIENT_PC` | 1 |
| `ASBPP_CLIENT_MOBILE` | 2 |

## Native

| Native | Kembalian | Keterangan |
| --- | --- | --- |
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool berubah | Sekali per `OnPlayerUpdate`. Memajukan jendela satu detik. |
| `ASBPP_Sample(playerid, ping_ms, Float:loss_pct)` | bool berubah | Sampel eksplisit untuk timer 1 detik. `loss_pct < 0` memakai nilai server bila tersedia. |
| `ASBPP_OnPlayerDisconnect(playerid)` | bool | Menghapus state pemain agar slot yang dipakai ulang mulai bersih. |
| `ASBPP_GetTier(playerid)` | int 0..3 | NORMAL untuk pemain tidak dikenal. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Jendela terakhir, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Radius budget dalam meter. |
| `ASBPP_GetHUDHz(playerid)` | int | Laju HUD tier. |
| `ASBPP_GetHUDHzFor(playerid, hud_class)` | Float | Laju untuk satu kelas HUD. |
| `ASBPP_HUDDue(playerid)` | bool | Gate kelas NORMAL. |
| `ASBPP_HUDDueClass(playerid, hud_class)` | bool | Gate untuk kelas tertentu. |
| `ASBPP_SetTier(playerid, tier)` | bool berubah | Override manual. |
| `ASBPP_SetClientClass(playerid, client_class)` | bool berubah | Menerapkan penalty dan tier awal untuk kelas terdeteksi. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Nilai mentah. |
| `ASBPP_GetTierCounts(&minimal, &low, &normal, &high)` | bool | Jumlah pemain per tier. |
| `ASBPP_GetStreamerBaseRadius()` | Float | `streamer.base_radius_m` dari konfigurasi. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Membaca ulang berkas; false bila gagal dibuka atau di-parse. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stock

```pawn
bool:ASBPP_IsThrottled(playerid);                     // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:dasar); // min(dasar, radius)
bool:ASBPP_HUDReady(playerid);                        // alias ASBPP_HUDDue
bool:ASBPP_CheckTierChange(playerid);                 // memicu callback di bawah
```

Dengan `#define ASBPP_USE_STREAMER` dan streamer Incognito aktif:

```pawn
bool:ASBPP_ApplyStreamerBudget(playerid, bool:refresh = true);
```

Fungsi ini memanggil `Streamer_SetRadiusMultiplier` untuk tipe object, pickup,
checkpoint, race checkpoint, map icon, 3D label, dan actor, memakai
`radius / ASBPP_GetStreamerBaseRadius()`.

## Mode kompilasi

| Define | Efek |
| --- | --- |
| tidak ada | Deklarasi native; plugin wajib terpasang |
| `ASBPP_OPTIONAL` | Semua native menjadi stock yang mengembalikan tier 3, `ASBPP_STUB_RADIUS`, dan `true` |
| `ASBPP_USE_STREAMER` | Menambahkan `ASBPP_ApplyStreamerBudget` |

## Integrasi

```pawn
#define ASBPP_USE_STREAMER
#include <streamer>
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

public AsbppTick(playerid)                 // timer 1 detik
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

public HudTick(playerid)                   // timer frame
{
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_CRITICAL)) DrawVitals(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_NORMAL))   DrawSpeedo(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_COSMETIC)) DrawGps(playerid);
    return 1;
}
```

`OnASBPPTierChange` bersifat opsional. `ASBPP_CheckTierChange` hanya memanggilnya
bila public tersebut ada, sehingga tidak menimbulkan error bila tidak didefinisikan.

## Kelas klien

```pawn
#include <android-check>
ASBPP_SetClientClass(playerid, IsAndroidClient(playerid)
    ? ASBPP_CLIENT_MOBILE : ASBPP_CLIENT_PC);
```

Perangkat seluler mulai pada LOW dengan `client_penalty` dari konfigurasi; PC
mulai pada `start_tier`.

## Diagnostik

```pawn
new ping, jitter, score, tier, a, b, c, d, line[144];
ASBPP_GetStats(playerid, ping, jitter, score, tier);
ASBPP_GetTierCounts(a, b, c, d);
format(line, sizeof line, "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%.0f",
       tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
       ASBPP_GetHUDHzFor(playerid, ASBPP_HUD_NORMAL));
SendClientMessage(playerid, 0xFFFFFFFF, line);
```

## Jaminan perilaku

- Satu perubahan tier per pemain per 5 detik, satu langkah setiap kali.
- Tidak ada perubahan pada 5 detik atau 5 sampel pertama setelah connect.
- Maksimal 6 perubahan per pemain per menit.
- Satu detik yang buruk tidak mengubah tier.
- Pemain tidak dikenal atau sudah keluar melaporkan NORMAL, 150 m, dan 10 Hz,
  tidak pernah nol.
- Chat, dialog, command, damage, dan pergerakan tidak pernah terpengaruh.
