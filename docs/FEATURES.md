# Features

## Cross-platform native runtime (Windows, Web, Android)
- **Criteria:** Playable on Windows (SDL3), Web (WebAssembly + WebGL2/Canvas), and Android (SDL3 + Gradle APK) from the player's own ISO, with zero game data in git or releases.
- **How:** Shared `hell2k_host` submodule + `src/jit/` Region JIT + `src/game/` Coded Arms adapter + platform frontends in `src/app/`, `src/web/`, `web/`, and `android/`.
- **Status:** In progress.

## 60 FPS mode (preselected everywhere)
- **Criteria:** Smooth 60 FPS gameplay without breaking movement speed or physics, preselected by default across Windows, Web, and Android, with option to switch to 30/20 FPS original pacing.
- **Status:** Planned.

## Smooth Aim (Dual-Stick / Touch-Drag / Mouse)
- **Criteria:** Direct analog camera yaw/pitch control on right stick (gamepad), touch drag (mobile/web), and mouse (desktop/web), replacing the original face-button digital look while keeping all control types (A-D) consistent.
- **Status:** Planned.

## Unified FPS Touch Controls
- **Criteria:** Single ergonomic FPS touch layout (no lite/full split) visible on Web and Android, automatically hidden when physical gamepad or hardware Android buttons are used and restored on touch.
- **Status:** Planned.

## Memory Card & E2EE Save Sync
- **Criteria:** Parse Coded Arms saves (`docs/SAVEDATA.md`) to display weapons, sector/level progress, and stats in the Memory Card UI; support ZIP export/import and E2EE cross-device sync via `relay-save-now`.
- **Status:** Planned.

## Settings Parity & Optional BGM Music Player
- **Criteria:** Match `bomb2k5`/`hell2k` settings across Web Extra Options, Desktop overlay, and Android launcher; include an in-app soundtrack player reading tracks from the player's own disc if feasible.
- **Status:** Planned.
