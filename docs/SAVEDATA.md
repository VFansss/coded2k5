# Savedata Format (`CODED.ARM`)

Tested edition: **Coded Arms (Europe) (`ULES-00124`, v1.00)**.

## Directory layout

Coded Arms stores up to **5 save slots** under the Memory Stick savedata directory:

```text
ms0:/PSP/SAVEDATA/
  ULES00124000/   (Slot 1)
    CODED.ARM
    PARAM.SFO
    ICON0.PNG
    PIC1.PNG
  ULES00124001/   (Slot 2)
  ULES00124002/   (Slot 3)
  ULES00124003/   (Slot 4)
  ULES00124004/   (Slot 5)
```

- Europe (`ULES-00124`) uses directory prefix `ULES00124` + 3-digit zero-padded slot index (`000`–`004`).
- USA (`ULUS-10019`) uses directory prefix `ULUS10019` + `000`–`004`.
- The primary payload filename in every slot is `CODED.ARM`.

## `PARAM.SFO` metadata

When saving via `sceUtilitySavedataInitStart` (`SaveData_Save`), Coded Arms populates standard PSP `PARAM.SFO` keys:

| Key | Format | Contents |
| --- | --- | --- |
| `TITLE` | UTF-8 | `"CODED ARMS"` |
| `SAVEDATA_TITLE` | UTF-8 | Player / profile name (defaults to `"NewData"` until renamed) |
| `SAVEDATA_DETAIL` | UTF-8 | Multi-line progress summary built by `SaveData_BuildDetailText` |
| `SAVEDATA_DIRECTORY` | UTF-8 | e.g. `"ULES00124000"` |

### `SAVEDATA_DETAIL` format

`SaveData_BuildDetailText` formats the localized detail block using the strings adjacent to `CODED.ARM` in `BOOT.BIN`:

- **In a Sector / Battlefield:**
  ```text
  SECTOR 01:
      BASE  Lv. 3
  Files decoded: 12
  Jack in time: 01:24:15
  ```
- **In the Terminal:**
  ```text
  SECTOR 02: TERMINAL
  Files decoded: 28
  Jack in time: 03:10:42
  ```

Stage identifiers referenced by `SaveData_BuildDetailText`:
- `STAGE_TRAINING` (`TRAINING`)
- `STAGE_BASE` (`BASE`)
- `STAGE_CITY` (`CITY`)
- `STAGE_RUINS` (`RUINS`)
- `STAGE_INFINITY` (`INFINITY`)

## Memory Card summary & E2EE Sync

- The Memory Card UI and E2EE Sync (Web, Windows, Android) inspect occupied slots (`ULES00124000`–`004` / `ULUS10019000`–`004` and Contagion `ULES00718*` / `ULUS10249*`), normalize fullwidth ASCII characters (`U+FF01`–`U+FF5E`, `U+3000`) from `PARAM.SFO`, parse `SAVEDATA_TITLE` and `SAVEDATA_DETAIL` across all supported languages (En/Fr/De/Es/It) plus Contagion's `PROFILE.SAV` Lua table (`player_name`, `missions_available`, `video_list`), and display both local and remote progress with `+/-` playtime, files-decoded, sector, and mission deltas.
- Cross-device E2EE save sync uses `relay-save-now` (`https://relay-save-now.sss-net.workers.dev/v1/games/coded2k5`) with unique encryption labels (`coded2k5-mc-*`), transfers companion `PARAM.SFO` alongside `CODED.ARM` / `PROFILE.SAV` (with `.bak` backups for both), and guards against overwriting one game with the other.
- After importing or receiving a save while the game is running, the session restarts so the game reloads the updated Memory Stick data instead of overwriting it from RAM.

## Coded Arms: Contagion (`PROFILE.SAV`)

Tested edition: **Coded Arms: Contagion (Europe) (`ULES-00718`, v1.00)**.

```text
ms0:/PSP/SAVEDATA/
  ULES00718PROFILE.P00/   (Profile slot 0)
    PROFILE.SAV           (131,076 bytes: 4-byte LE payload size 0x00020000 + serialized Lua table)
    PARAM.SFO
    ICON0.PNG
    PIC1.PNG
```

- Europe (`ULES-00718`) uses directory prefix `ULES00718` (`ULES00718PROFILE.P00`, `P01`, ...); USA (`ULUS-10249`) uses `ULUS10249`.
- `PARAM.SFO` populates `TITLE = "Coded Arms® Contagion"`, `SAVEDATA_TITLE = <profile name>`, `SAVEDATA_DETAIL = "Profile"`, `SAVEDATA_DIRECTORY = "ULES00718PROFILE.P00"`.
- `PROFILE.SAV` begins with a 32-bit little-endian size (`0x00020000`) followed by a tagged serialized key/value table (`t` = table, `n` = float32, `s` = length-prefixed string) containing `missions_available`, `player_name`, `video_list`, and `multiplayer`.
- Both `web/saves.js` and the E2EE Memory Card Sync recognize `ULES00718*` and `ULUS10249*` directories alongside Coded Arms 1 slots.

## Asynchronous Multiplayer Sidecar (`CODED_ASYNC.JSON`)

To keep native PSP save files (`CODED.ARM`, `PROFILE.SAV`) 100% authentic and compatible with real PSP hardware and PPSSPP, all asynchronous multiplayer state is stored in a separate JSON sidecar:

```text
ms0:/PSP/SAVEDATA/CODED_ASYNC.JSON
```

Fields:
- `version`: schema version (`1`).
- `agentId`: anonymous 16-character Crockford Base32 identifier generated locally (used for server & client self-exclusion so you never see your own echoes).
- `agentName`: sanitized display handle (up to 16 ASCII characters), automatically synced from the player's active *Coded Arms* in-game profile (`g_gameOptions + 0x1C2` / `PARAM.SFO`), falling back to `"AGENT-XXXX"` before a profile name is created.
- `onlineEnabled`: whether Monthly Async Multiplayer is enabled (`true` / `false`, toggleable only in the Main Menu's **ASYNC ONLINE** screen before loading a save).
- `monthId`: active UTC monthly cycle (`YYYY-MM`, automatically resets rotation slots on rollover).
- `campaignSlot` (`0..9`) / `infinitySlot` (`0..4`): player's current monthly seed rotation slot (increments on death).
- `echoesSeen`, `echoesAvenged`, `echoesShared`: cumulative personal async telemetry displayed in the Memory Card UI and preserved in ZIP backups.
