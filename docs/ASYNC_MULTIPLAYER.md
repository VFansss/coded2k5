# Asynchronous Multiplayer Design Proposal

*Status: Architectural proposal for a future server phase. The game remains 100% playable offline.*

## Why Coded Arms is uniquely suited for asynchronous multiplayer

Unlike traditional linear FPS titles, *Coded Arms* is a **procedural roguelite FPS**: every sector floor (Base, City, Ruins, and all 99 floors of Infinity) is generated on the fly from an explicit **`rand_seed`** (`RlvPassage_LoadParams`, `RlvRoom_LoadParams`, `RlvRamp_LoadParams`). Because our runtime already controls guest memory and reads end-of-floor results (`BattleLog` / `Result_DrawSectorComplete`), we can deliver genuinely fun, replayable multiplayer modes with **zero real-time netcode**, tiny HTTP/JSON payloads, and a minimal Cloudflare Worker + SQLite Durable Object backend (following the same pure-core + Bun/Cloudflare pattern as `relay-save-now` and `open-oca`).

---

## Proposed Modes

### 1. Daily A.I.D.A. Dive (Daily Seeded Sector Run)
Inspired by *Spelunky Daily Challenge*, *The Binding of Isaac Daily Run*, and *Slay the Spire Daily Climb*.

- **How it plays:** Every 24 hours (UTC), the server publishes a single daily challenge JSON (~200 bytes):
  ```json
  { "date": "2026-12-26", "seed": 194827163, "sector": "BASE", "floor": 5, "modifier": "SIDEARM_ONLY" }
  ```
- **Host integration (~30 lines of C++):** Hook Coded Arms's procedural RNG / `rand_seed` loader (the same pattern proven in `bomb2k5`'s `bomb_seed.cpp`) so every player enters the exact same rooms, corridors, enemy spawns, and weapon crates.
- **Submission:** When the player reaches the Escape Gate, the host reads the verified run metrics from guest RAM (clear time, enemies deleted, damage taken, weapon used, accuracy) and POSTs a ~300-byte JSON result to the daily leaderboard.
- **Why it works:** Zero latency sensitivity, works on Web, Windows, and Android (even on spotty mobile data), and creates a shared daily community competition.

### 2. Bounty Seed Codes (`K7Q-2MF`) & Holo-Ghost Trails
Inspired by *Trackmania* ghosts and *Neon White* friend leaderboards.

- **How it plays:** After clearing any procedural floor, a player can click **Share Seed** to generate a 6-character Crockford code (`K7Q-2MF`, reusing the `relay-save-now` alphabet) representing the `(seed, sector, floor)` tuple plus their clear time.
- **Optional Holo-Ghost (~2 KB gzipped):** While running a seeded floor, the host samples the player's `(x, y, z, yaw)` from `player + 0x1E0` / `+0x51C` once per second (16 bytes/sec → ~2 KB for a 2-minute floor). When a friend enters the same code, the host draws a translucent wireframe cyber-marker along the ghost's path at no CPU cost.
- **Why it works:** Friends can asynchronously race identical procedurally generated arenas without ever needing to be online at the same time.

### 3. Weekly Rotating Campaign Seed Pool & Non-Invasive Death-Echo Beacons
Inspired by *Dark Souls* bloodstains and *Nier: Automata* / *Death Stranding* asynchronous presence.

- **Why not pure random seeds for Death-Echoes?** In *Coded Arms*, the 36 campaign floors (6 sectors × 6 procedural floors) and all 99 *Infinity* floors are generated from a PRNG seed, so raw `(x, y, z)` death coordinates from unrelated seeds would not match the room geometry.
- **Weekly rotating seed pool (preserves roguelite feel):**
  - Instead of storing hundreds of seeds on the server, the server publishes a single weekly seed token (`week_id`, e.g. `2026-W52`).
  - Each floor derives a deterministic pool of **10 rotating seeds** for campaign floors (`slot ∈ 0..9`) and **3–5 rotating seeds** for *Infinity* floors (to keep beacon density high on deep floors):
    ```text
    seed = hash(week_id, sector, stage, level, slot)
    ```
  - On death, the player advances to `(slot + 1) % pool_size`, so every retry generates a genuinely different roguelite layout while concentrating all players of that week into shared map variants.
  - (*Coded Arms: Contagion* uses hand-crafted UE2 levels, so its coordinates align natively on every mission without seed overrides.)
- **Non-invasive Death-Echoes (0 gameplay cheats):**
  - Finding a Death-Echo never grants artificial buffs or breaks game balance.
  - **Tactical Intel:** approaching an echo displays a discreet HUD tag (e.g. `"ECHO: Agent_X — defeated by Heavy Mech (Pulse Rifle Lv.3)"`), warning of ambushes ahead.
  - **Echo Avenged:** clearing the room or floor where another agent fell without dying records an *"Echo Avenged"* event for both players' async profiles.
- **Sidecar stats & Memory Card integration (PSP save integrity preserved):**
  - Async stats (`echoes_decoded`, `echoes_avenged`, `weekly_runs`, `floors_survived`, current rotation slot) are **never written inside `CODED.ARM` or `PROFILE.SAV`** so native PSP saves remain 100% compatible with real PSP hardware and PPSSPP.
  - Instead, they live in a lightweight sidecar file (`CODED_ASYNC.JSON`) inside the same save directory, so they are **automatically included in E2EE Memory Card Sync** (`relay-save-now`) and displayed alongside the game save stats in the Memory Card UI on Web, Android, and Desktop.

### 4. Terminal Data Drops (Asymmetric Floor Messages)
Inspired by *Dark Souls* messages and *Death Stranding* signs.

- **How it plays:** On shared weekly/daily floors, players can drop a short pre-composed tactical tag from a fixed vocabulary (e.g., `"Sniper ahead"`, `"Health drop here"`, `"Boss weakness: Plasma"`) at their current `(x, y, z)` coordinates.
- **Safety & legality:** Fixed enum templates + coordinates only — no free-text moderation burden, zero copyrighted game strings, and ~64 bytes per drop.

---

## Technical Feasibility & Server Budget

| Component | Implementation | Estimated Effort |
| --- | --- | --- |
| Guest seed hook (`src/game/sector_seed.cpp`) | Intercept `rand_seed` / RNG caller in `Rlv*` | Small (~100 LOC C++) |
| Run telemetry reader | Read clear time, kills, damage, player coords | Small (~80 LOC C++) |
| Server (`server/` or sibling Worker) | Pure TypeScript core + Bun + Cloudflare Worker + SQLite Durable Object | Small (~400 LOC TS) |
| Anti-cheat sanity checks | Bound impossible clear times, verify deterministic seed hash, rate-limit per IP | Built into Worker |
| Cost & bandwidth | ~1–3 KB per run; easily fits Cloudflare Workers free tier (100k req/day) | Negligible |

## Non-goals
- Real-time low-latency deathmatch / Ad-hoc WLAN tunneling is intentionally excluded from this proposal due to high bandwidth, NAT traversal, and frame-sync complexity.
