# API Pawn

[English](API.md) | Bahasa Indonesia

Fungsi berikut memiliki nama dan perilaku yang sama pada open.mp dan SA-MP.
Diperlukan `#include <asbpp>` serta komponen atau plugin `ASBPP` yang sudah
dimuat.

## Konstanta tier

| Konstanta | Nilai |
| --- | --- |
| `ASBPP_TIER_MINIMAL` | 0 |
| `ASBPP_TIER_LOW` | 1 |
| `ASBPP_TIER_NORMAL` | 2 |
| `ASBPP_TIER_HIGH` | 3 |

## Native

| Native | Kembalian | Keterangan |
| --- | --- | --- |
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool berubah | Dipanggil sekali per `OnPlayerUpdate`. Menjalankan jendela satu detik. |
| `ASBPP_GetTier(playerid)` | int 0..3 | Mengembalikan NORMAL untuk pemain yang tidak dikenal. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Skor jendela terakhir, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Radius budget dalam meter. |
| `ASBPP_GetHUDHz(playerid)` | int | Target laju pembaruan HUD. |
| `ASBPP_HUDDue(playerid)` | bool | Bernilai true maksimal `GetHUDHz()` kali per detik. |
| `ASBPP_SetTier(playerid, tier)` | bool berubah | Override manual. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Nilai mentah untuk diagnostik. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Membaca ulang berkas tanpa restart. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stock

```pawn
bool:ASBPP_IsThrottled(playerid);                     // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:dasar); // min(dasar, radius)
bool:ASBPP_HUDReady(playerid);                        // alias ASBPP_HUDDue
```

## Integrasi

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

public HudTick(playerid)
{
    if (!ASBPP_HUDDue(playerid)) return 0;
    UpdateSpeedo(playerid);
    return 1;
}

CreateDynamicObject(model, x, y, z, rx, ry, rz, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

Apabila streamer hanya menerima satu jarak global, budget harus dimasukkan ke
jarak per pemain yang didukung streamer tersebut. ASBPP tidak membuat object
sendiri.

## Command diagnostik

```pawn
CMD:asbpp(playerid, params[])
{
    #pragma unused params
    new ping, jitter, score, tier, line[128];
    ASBPP_GetStats(playerid, ping, jitter, score, tier);
    format(line, sizeof line, "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%d",
           tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
           ASBPP_GetHUDHz(playerid));
    SendClientMessage(playerid, 0xFFFFFFFF, line);
    return 1;
}
```

## Jaminan perilaku

- Maksimal satu perubahan tier per pemain per 5 detik, satu langkah setiap kali.
- Satu detik yang buruk tidak mengubah tier (dwell 3 detik, smoothing 1.5 detik).
- Pemulihan memerlukan minimal 10 detik kondisi sehat yang berkelanjutan.
- Pemain yang tidak dikenal atau sudah keluar melaporkan NORMAL, 150 m, dan
  10 Hz, tidak pernah nol.
- Chat, dialog, command, damage, dan pergerakan tidak terpengaruh.
