# API Pawn

Fungsi sama di open.mp dan SA-MP. Butuh `#include <asbpp>` dan komponen atau
plugin `ASBPP` yang sudah dimuat.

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
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool berubah | Panggil sekali per `OnPlayerUpdate`. Menjalankan jendela 1 detik. |
| `ASBPP_GetTier(playerid)` | int 0..3 | NORMAL untuk pemain tak dikenal. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Jendela terakhir, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Radius budget dalam meter. |
| `ASBPP_GetHUDHz(playerid)` | int | Target refresh HUD. |
| `ASBPP_HUDDue(playerid)` | bool | True maksimal `GetHUDHz()` kali per detik. |
| `ASBPP_SetTier(playerid, tier)` | bool berubah | Override manual. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Nilai mentah. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Baca ulang tanpa restart. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stock

```pawn
bool:ASBPP_IsThrottled(playerid);                    // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:dasar); // min(dasar, radius)
bool:ASBPP_HUDReady(playerid);                       // alias ASBPP_HUDDue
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

Kalau streamer hanya menerima satu jarak global, masukkan budget ke jarak per
pemain yang didukungnya. ASBPP tidak membuat object.

## Command debug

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

- Maksimal satu perubahan tier per pemain per 5 detik, satu langkah.
- Satu detik buruk tidak mengubah tier (dwell 3 detik, smoothing 1.5 detik).
- Pemulihan butuh minimal 10 detik kondisi sehat.
- Pemain tak dikenal atau sudah keluar melaporkan NORMAL, 150 m, 10 Hz. Tidak
  pernah 0.
- Chat, dialog, command, damage, dan pergerakan tidak terpengaruh.
