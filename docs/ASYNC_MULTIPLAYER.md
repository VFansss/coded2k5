# Asynchronous Multiplayer Specification (`coded2k5` A.I.D.A. Async Network)

*Living specification — kept in sync with `server/`, `src/core/async_protocol.*`, `src/game/async_runtime.*`, `web/`, and `android/`.*

---

## 1. Goals & Core Principles

1. **Zero real-time netcode, zero lag, 100% playable offline:** Every online feature is asynchronous HTTP+JSON with minimal payload sizes (< 1 KB per request) and zero polling loops.
2. **Monthly shared cycles (`YYYY-MM`):** Cycles rotate on the **1st of each month at 00:00 UTC**, giving small playerbases a full month to populate echoes and compare runs without feeling empty.
3. **Never break PSP saves or game balance:**
   - Echoes never grant buffs, damage bonuses, or artificial items.
   - Async state lives exclusively in the sidecar `ms0/PSP/SAVEDATA/CODED_ASYNC.JSON` — `CODED.ARM` and `PROFILE.SAV` remain 100% authentic and compatible with real PSP hardware and PPSSPP.
4. **Always visible, always toggleable (with save-lock safety):**
   - When Online Async is active, a bright green dot + **`ONLINE`** badge is always shown right next to **`60 FPS`** in the HUD (`60 FPS` · `● ONLINE`).
   - When disabled (Offline), the indicator hides and the client makes **0 network calls**.
   - Online Async can only be toggled from the dedicated **ASYNC ONLINE** screen accessible from the **Main Menu** (before a save is loaded). Once a save is loaded, the toggle locks until the player returns to the Main Menu.
5. **Self-exclusion & organic floor density:**
   - A player **never** sees their own echoes (enforced by both server `?ex=<agent_id>` and client filter).
   - Every loaded floor caps echoes at **at most 6 echoes** (balanced mix: up to 3 death echoes + up to 3 milestone/discovery echoes), downloaded in a single tiny request on floor entry.

---

## 2. Monthly Cycle & Rotating Seed Pool

### Cycle identity
- `month_id`: UTC calendar month `YYYY-MM` (e.g. `2026-12`).
- `expires_at`: UTC epoch milliseconds of the 1st day of the next month `00:00:00.000Z`.
- `remaining_sec`: `max(0, floor((expires_at - now) / 1000))`.

### Deterministic seed derivation (identical in TypeScript server and C++20 core)
Uses **FNV-1a 32-bit** mixed with Murmur3 finalizer (`fmix32`) for exact cross-language determinism across TypeScript, C++, WebAssembly, and ARM64:

```text
month_seed = mix32(fnv1a32("coded2k5:month:v1:" + month_id))
floor_seed = mix32(fnv1a32("coded2k5:floor:v1:" + month_id + ":" + game + ":" + sector + ":" + stage + ":" + level + ":" + slot))
```

- **Display code (`seed_code`):** 6-character Crockford Base32 code (`XXX-XXX`, alphabet `0123456789ABCDEFGHJKMNPQRSTVWXYZ`) derived from `month_seed`.
- **Pool sizes:**
  - *Coded Arms* Campaign (6 sectors × 6 floors = 36 floors): **10 rotating slots** (`slot ∈ 0..9`).
  - *Coded Arms* Infinity (99 floors): **5 rotating slots** (`slot ∈ 0..4`) to keep echo density healthy on deep floors.
  - *Coded Arms: Contagion*: fixed UE2 maps share world coordinates natively (`slot = 0`).
- **Rotation rule:** When the player dies on a floor, `slot` increments `(slot + 1) % pool_size` and persists to `CODED_ASYNC.JSON`. Retrying produces a fresh roguelite layout while concentrating all players of that month into shared layouts.
- **Guest RNG hook (*Coded Arms*):** When Online Async is active, `src/game/async_runtime.cpp` intercepts `Rlv_SetRandSeed` (EU `0x08835F20` / US `0x08835D88`, writing `g_rlvRandSeed` at EU `0x08A452E4` / US `0x08A3AA64`) and supplies `floor_seed` for the current `(sector, stage, level, slot)`.

---

## 3. Echo Types & Anti-Spam Rules

### Echo kinds (`k`)
| Wire code | Enum | Trigger | Example HUD Intel |
| --- | --- | --- | --- |
| `d` | `death` | Player dies (`player + 0x95D` transitions `0 -> 1`) | `ECHO: Agent_K7 fell here (Pulse Rifle Lv.3)` |
| `w` | `weapon_found` | Player discovers/picks up a new weapon | `DISCOVERY: Agent_M2 found Plasma Rifle here` |
| `u` | `upgrade_found` | Player picks up an optiskill / upgrade / boost | `DISCOVERY: Agent_R4 found Optiskill Boost here` |
| `l` | `weapon_level` | Player's equipped weapon reaches a new level (`>= 2`) | `MILESTONE: Agent_V9 reached Pulse Rifle Lv.4` |

### Echo interaction & balanced supply bonus
- **Proximity intel + light supply bonus:** Approaching within `45.0` world units of another player's unseen echo displays a discreet cyber-green Tactical Intel bar showing that player's nickname and event for ~4.5 seconds, marks the echo as `seen` (once per echo), and grants a modest, balanced supply pickup:
  - **`+10 HP`** (capped at player's current max HP) if the player is wounded, **or**
  - **`+1 ammo pack`** for the player's equipped weapon (from `g_ammo_param_table`, capped at max ammo) if already at full health.
- **Player Nickname (`agentName`):** Automatically read from the player's active *Coded Arms* in-game profile (`g_gameOptions + 0x1C2` in Guest RAM, EU `0x09BEDAD0` / US `0x09BE3250`, plus `PARAM.SFO` `SAVEDATA_TITLE` fallback with Full-Width UTF-8 normalization — no extra online nickname setting required), falling back to `AGENT-XXXX` until a profile name is entered. Strictly sanitized to 1..16 safe ASCII chars (`[A-Za-z0-9 _.-]`) on both client and server.
- **Echo Avenged:** Clearing a floor without dying while ≥ 1 other agent's `death` echo was present on that floor increments `echoes_avenged` locally and sends one tiny `POST /api/avenge` notification.

### Bandwidth & anti-spam controls
- **Client side:**
  - `GET /api/cycle`: called **once** on boot / when opening the **ASYNC ONLINE** screen (cached for 5 minutes; ~180 bytes).
  - `GET /api/floor`: called **once** when entering a floor (`limit=6`, `ex=<agent_id>`; ~600 bytes max). Zero requests while exploring the floor.
  - `POST /api/echo`: at most **1 `death` echo** per death, and at most **1 random/milestone echo (`w`/`u`/`l`) per floor** (probabilistically sampled with a 50% organic gate after the first new discovery so players are not flooded and server traffic stays tiny).
- **Server side:**
  - Edge rate limiting (Cloudflare `LIMITER` + per-IP token bucket in Bun).
  - Strict field bounds: `agent_id` 8..32 alnum chars, `agent_name` 1..16 sanitized ASCII chars (no HTML/free text), `kind ∈ {d, w, u, l}`, `sector ∈ 0..15`, `stage ∈ 0..15`, `level ∈ 0..99`, `slot ∈ 0..9`, finite coordinates `|x|,|y|,|z| <= 100000`, `weapon_id ∈ 0..255`, `weapon_level ∈ 0..20`.
  - Per-floor response cap: `min(requested, 6)`, split into at most 3 `death` + 3 milestone echoes (filling unused slots from the other bucket up to 6), strictly excluding `agent_id == exclude`.

---

## 4. In-Game Main Menu & HUD UX

### Main Menu extra entry (`ASYNC ONLINE`)
- Styled natively in *Coded Arms*'s exact Main Menu (`Title Disp::GameSelect` — `New Game` / `Load Game` / `ASYNC ONLINE ● ON`), matching Konami's condensed phosphor-green `#77FFAC` / amber-orange `#FFA737` typography and extending the cursor Y calculation (`patch_game_select_cursor`) so Konami's real animated 3×3 pixel-dot cursor slides directly onto `ASYNC ONLINE`.
- Selecting **`ASYNC ONLINE`** opens a dedicated in-game overlay screen containing:
  1. **Concise explanation:** 2–3 crisp lines explaining Offline vs Online Async (monthly shared seeds, other agents' death & discovery echoes, zero cheats, zero real-time lag).
  2. **Monthly Cycle Info:**
     - Active month & seed (`2026-12 · SEED K7Q-2MF`)
     - Live countdown timer to month rollover (`5d 07h 48m`)
     - Saved monthly echoes count (`Echoes this month: 42`) and unique active agents (`Agents: 9`)
  3. **Mode Toggle (`ONLINE ASYNC` / `OFFLINE`):**
     - Toggleable freely while in the Main Menu before loading a save.
     - **Save-load lock:** Once a save is loaded (`save_loaded == true`), the toggle displays `LOCKED — RETURN TO MAIN MENU TO CHANGE` and refuses toggling until returning to the Main Menu.

### In-Game HUD Indicator
- Whenever Online Async is enabled, a bright green dot + **`ONLINE`** pill appears immediately to the **right** of the **`60 FPS`** pill (`[ 60 FPS ] [ ● ONLINE ]`) across Android (`GameActivity.java`), Web (`web/index.html` + `web/app.js`), and Desktop (`src/app/screen.cpp` overlay).
- When Offline, the badge is hidden.

---

## 5. Sidecar Storage (`CODED_ASYNC.JSON`)

Stored at `ms0/PSP/SAVEDATA/CODED_ASYNC.JSON` (and `ms0_contagion/PSP/SAVEDATA/CODED_ASYNC.JSON` for Contagion). Never touches `CODED.ARM` or `PROFILE.SAV`.

```json
{
  "version": 1,
  "agentId": "A7K9M2P4Q8R1T5W3",
  "agentName": "AGENT",
  "onlineEnabled": true,
  "monthId": "2026-12",
  "campaignSlot": 0,
  "infinitySlot": 0,
  "echoesSeen": 12,
  "echoesAvenged": 4,
  "echoesShared": 7
}
```

- Automatically preserved in ZIP exports/imports and E2EE Memory Card Sync (`relay-save-now`).
- Rendered in the Memory Card recap alongside game save stats.

---

## 6. Server Architecture & Admin Monitor (`server/`)

Lives in `server/` inside this repository, following the exact pure-core + Bun + Cloudflare Worker SQLite Durable Object architecture of `relay-save-now` and `open-oca`.

### Endpoints
| Method & Path | Purpose | Typical Payload |
| --- | --- | --- |
| `GET /health` | Health check | `{"ok":true,"version":"0.2.0"}` |
| `GET /api/cycle?g=ca1&a=<agent>` | Monthly cycle seed, countdown, echo count, unique agents (increments `cycle_info` counter) | ~180 B |
| `GET /api/floor?g=ca1&m=YYYY-MM&s=0&st=0&l=0&sl=0&ex=<agent>&n=6` | Fetch ≤ 6 echoes for a floor excluding caller (increments `floor_fetch` counter) | ~600 B |
| `POST /api/echo` | Submit 1 death or milestone echo (increments `echo_post` counter) | ~160 B |
| `POST /api/avenge` | Mark a death echo avenged by another agent (increments `avenge_post` counter) | ~90 B |
| `GET /monitor` | Self-contained cyber-green admin dashboard (gated by `MONITOR_TOKEN`) | HTML |
| `GET /monitor/api/live` | Current monthly cycle, unique players, active echoes by kind, request counters | JSON |
| `GET /monitor/api/summary?range=day\|7d\|30d\|all` | Rolling traffic & echo statistics per day | JSON |
| `GET /monitor/api/echoes?m=YYYY-MM&k=all\|d\|w\|u\|l&n=100` | Filterable list of monthly ghosts/echoes | JSON |
| `GET /monitor/api/events?n=100` | Recent server activity & rejections | JSON |

### Admin Dashboard (`/monitor`) Metrics
Inspired by `relay-save-now` and `open-oca`, protected by `Authorization: Bearer <MONITOR_TOKEN>` (returns `404` when `MONITOR_TOKEN` is unset):
- **Monthly Cycle Status:** current `YYYY-MM`, `seedCode`, countdown timer, total echoes stored this month.
- **Player Activity:** unique agents this month, unique agents today, total avenges.
- **Request Counters:** exact counts of `GET /api/cycle` ("monthly info" requests), `GET /api/floor`, `POST /api/echo`, `POST /api/avenge`, and `429` rate-limited requests — both live and bucketed by day (`Today`, `7 days`, `30 days`, `All time`).
- **Monthly Ghosts Inspector:** filterable table by kind (`death`, `weapon_found`, `upgrade_found`, `weapon_level`) and sector, showing agent, floor/slot, weapon/level, coordinates, avenged count, and timestamp.
