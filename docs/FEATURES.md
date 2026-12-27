# Features

## Cross-platform native runtime (Windows, Web, Android)
- **Criteria:** Playable on Windows (SDL3), Web (WebAssembly + WebGL2), and Android (ARM64 APK) from the player's own ISO, with zero game data in git or releases. Linux and macOS native releases are planned for future versions.
- **How:** Shared `hell2k_host` submodule (`patches/0001..0027`) + `src/jit/` Region JIT + `src/game/` Coded Arms adapter + platform frontends in `src/app/`, `src/web/`, `web/`, and `android/`.
- **Status:** Implemented and verified (`dist/windows`, `dist/web`, `dist/android`, all passing `build.py check legal`).

## True 60 FPS mode (preselected everywhere, live toggle)
- **Criteria:** Smooth 60 FPS gameplay in both menus and 3D levels at authentic 1.0x movement/physics speed, preselected by default across Windows, Web, and Android, with live in-game toggle and Extra Options switch back to original 20/30 FPS.
- **How:** `coded2k5::apply_frame_rate()` sets `g_system` (`interval = 1`, `60 FPS`) and updates `g_objMgr` timescale (`+0x158 = 30/fps = 0.5f`, `+0x15C = fps/30 = 2.0f`) live each frame; live toggle via `F5` (Desktop/Web), stage bar button + Extra Options (Web), and top-right HUD button + Launcher switch (Android).
- **Status:** Implemented, calibrated (43.9 units/s at 60 FPS vs 43.2 units/s original 20 FPS), and preselected everywhere (`tests/test_game_state.cpp`).

## Smooth Aim (Dual-Stick / Touch-Drag / Mouse)
- **Criteria:** Direct analog camera yaw/pitch control on right stick (gamepad), touch drag (mobile/web), and mouse (desktop/web), replacing the original face-button digital look while keeping sensitivity, zoom scaling, and Invert Y consistent.
- **How:** `coded2k5::game::apply_smooth_aim()` writes `player + 0x51C` (yaw) and `player + 0x524` (pitch, clamped to ±75 deg) directly when `player_in_control()` is true, verified by byte signatures for both `ULES-00124` (EU) and `ULUS-10019` (US).
- **Status:** Implemented across Windows (`src/app/main.cpp`), Web (`src/web/main.cpp` + `web/app.js`), and Android (`TouchOverlayView.java` + `GameActivity.java`).

## Unified FPS Touch Controls
- **Criteria:** Single ergonomic FPS touch layout (no lite/full split) visible on Web and Android, automatically hidden when physical gamepad, keyboard, or hardware Android buttons are used and restored on touch; movement restricted strictly to the bottom-left thumbstick area while touching anywhere else outside the stick and buttons drives free-look Smooth Aim. Android gameplay forces landscape orientation on launch for both games.
- **How:** Bottom-left thumbstick hit circle + full-screen look-drag zone behind stick and buttons + dedicated Fire (with aim-while-firing), Zoom, Reload, Jump, Weapon Swap, Start/Select, and D-Pad buttons (`web/touch.css`, `web/app.js`, `android/.../TouchOverlayView.java`, `docs/TOUCH.md`); `SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight")` in `src/app/main.cpp` paired with `sensorLandscape` on `GameActivity`.
- **Status:** Implemented on Web and Android.

## Memory Card & E2EE Save Sync
- **Criteria:** Parse *Coded Arms* (`PARAM.SFO` + `CODED.ARM`, including fullwidth ASCII and all 5 EU languages) and *Contagion* (`PARAM.SFO` + `PROFILE.SAV`) saves (`docs/SAVEDATA.md`) to display player profile, Sector/Stage, Files decoded (or Missions unlocked), Jack-in time (playtime), Online Echoes telemetry, and `+/-` comparison deltas on both devices during sync; wrap long device names cleanly without clipping; support ZIP export/import and E2EE cross-device sync via `relay-save-now` (transferring companion `PARAM.SFO` alongside the save payload).
- **How:** `src/game/save_summary.{hpp,cpp}`, `web/saves.js`, `android/.../CodedSaveReader.java`, `android/.../SaveSummary.java`, `android/.../SaveCard.java`, `android/.../MemoryCardConfig.java`, `patches/0027-memory-card-ui-and-sfo-sync.patch`, plus `relay-save-now` PR #1 adding the `coded2k5` channel (`config/relay.json`).
- **Status:** Implemented and tested (`tests/test_relay.py`, `tests/test_save_summary.py`, `bun test` 14/14 in `relay-save-now`).

## Settings Parity & BGM Music Player
- **Criteria:** Match `bomb2k5`/`hell2k` settings across Web Extra Options, Desktop overlay, and Android launcher; include an in-app soundtrack player reading tracks from the player's own disc (`WaveData.bin`).
- **How:** Clean-room Sony VAG ADPCM decoder for KSS Wave Link Data (`src/core/kss_player.{hpp,cpp}`, `web/kss_music.js`, `tests/test_core.cpp`) streaming the 5 stereo BGM banks directly from the user's ISO in browser storage.
- **Status:** Implemented and tested (`tests/test_core.cpp`, `web/kss_music.js`).

## Monthly Asynchronous Multiplayer & Admin Monitor
- **Criteria:** Monthly shared procedural seed cycles (`YYYY-MM`), non-invasive Death & Milestone Echoes (weapon discovery, upgrade discovery, weapon level-up) displaying the player's profile nickname and awarding `+10 HP` or an ammo pack when collected, strict self-exclusion, ≤ 6 echoes per floor with minimal HTTP/JSON payloads, in-game `ASYNC ONLINE` Main Menu screen (locked once a save is loaded), always-visible `● ONLINE` badge beside `60 FPS` and `Hold Menu` when enabled, sidecar `CODED_ASYNC.JSON` synced with Memory Card, and a `server/` Bun + Cloudflare Worker backend with `/monitor` admin dashboard.
- **How:** Specification in `docs/ASYNC_MULTIPLAYER.md`; pure TypeScript backend + `/monitor` dashboard in `server/` (Bun SQLite + Cloudflare Durable Object SQLite, deployed at `coded2k5-async.sss-net.workers.dev`); C++20 deterministic protocol & sidecar in `src/core/async_protocol.{hpp,cpp}`; guest RNG hook (`Rlv_SetRandSeed`) & in-game cyber overlay in `src/game/async_runtime.{hpp,cpp}`; HUD indicator and minimal HTTP bridges across Android, Web, and Desktop.
- **Status:** Implemented, deployed, and verified on Windows, Web, and Android (`tests/test_async_protocol.cpp`, `bun test` in `server/`).

## Debug Mode (Isolated Saves) & Headless Autoplay
- **Criteria:** Separate debug save directory so test/debug saves never mix with real player saves; headless autoplay mode capable of entering 3D levels, defeating enemies, clearing levels, and verifying progression.
- **How:** Isolated `ms0_debug` root across Desktop (`--debug` / `CODED2K5_DEBUG=1`), Headless (`--debug 1`), Web (`?debug=1` / Extra Options checkbox -> `/coded2k5/ms0_debug`), and Android (Launcher switch -> `ms0_debug`). Headless `--autoplay 1 --debug-clear 1` navigates menus, enables Konami dev flags, aims/fires at enemies, clears levels, and advances across sectors (`src/headless/main.cpp`, `src/game/game_state.cpp`).
- **Status:** Implemented and verified (`LV. 01/06` -> `LV. 02/06` progression verified headless).

## Coded Arms: Contagion Support & Dual-Game Selection (Bonus — Lightly Tested)
- **Criteria:** Support both *Coded Arms* (`ULES-00124` / `ULUS-10019`) and *Coded Arms: Contagion* (`ULES-00718` / `ULUS-10249`, included as a lightly tested bonus) with strictly separated game code in `src/game/`, allowing the player to load the two ISOs separately and choose which game to launch on Windows, Web, and Android.
- **How:** Dedicated `src/game/contagion/` module (`contagion.{hpp,cpp}`, `contagion_state.{hpp,cpp}`) with VTimer HLE, `jkPsmfPlayer` HLE, `sceRtcGetAccumulativeTime`, and `patches/0022-io-clamp-read-to-file-size.patch`. Dual-game UI in `src/app/main.cpp` (`disc/` vs `disc_contagion/`), `web/` (two independent OPFS ISO slots with auto-routing by `DISC_ID`), and `android/` (two launcher cards passing `EXTRA_DISC_DIR`).
- **Status:** Implemented, unit-tested (`tests/test_contagion.cpp`), and verified through tutorial and Mission 1 on Android, Web, and Windows (full campaign playthrough still pending).

## Automatic System Language Detection
- **Criteria:** Launch *Coded Arms* (`ULES-00124`, En/Fr/De/Es/It) automatically in the player's OS/browser language without memory hacks while respecting any saved in-game language choice.
- **How:** `coded2k5::psp_language_from_code()` maps Android (`Locale.getDefault()`), Desktop (`SDL_GetPreferredLocales()`), and Web (`navigator.language`) to Sony PSP `PSP_SYSTEMPARAM_LANGUAGE_*` codes returned by `sceUtilityGetSystemParamInt(8)` and `sceImposeGetLanguageMode()` in `src/game/coded_arms.cpp`.
- **Status:** Implemented and unit-tested (`tests/test_game_state.cpp`).

## Android Launcher Parity & Dual-Game DocumentProvider
- **Criteria:** Match `bomb2k5`'s Android launcher experience and expose both games' Memory Cards cleanly in Android's system Files app without exposing extracted disc data.
- **How:** `LauncherActivity.java` provides a GitHub header link, per-game Change/Remove ISO actions, per-game Memory Card recap + E2EE Sync + ZIP Export/Import (`SaveBackup.java`), full Options (60 FPS, Resolution Scale, Show FPS, Skip Intro, Smooth Aim, Invert Y, Debug Mode), Controls overview, and About/Donate/Releases/Compatibility links. `CodedDocumentsProvider.java` exposes both `ms0` (*Coded Arms*) and `ms0_contagion` (*Contagion*) roots in Android's Files app with strict canonical-path sandboxing.
- **Status:** Implemented and verified.

## Local Private Builds (Dual-ISO, Never Redistributed)
- **Criteria:** Support local-only private builds (`windows-private`, `linux-private`, `macos-private`, `web-private`, `android-private`, and `chain for-private`) under gitignored `private/` that bundle **both** *Coded Arms* and *Coded Arms: Contagion* together and fail with a clear error if either ISO is missing from `.references/`. Public builds in `dist/` remain 100% free of game data.
- **How:** `tools/disc.py` (`CONTAGION_DISC_IDS`), `build.py` (`find_both_isos()`, `need_both_discs()`, `cmd_build_*_private`, `cmd_run_*_private`), `config/build-for.json` (`"private"` group), `src/app/main.cpp` (`SDL_GetBasePath()` bundled disc detection), `android/app/build.gradle.kts` (`-Pcoded2k5.bundleAssetsDir` + `HAS_BUNDLED_DISCS`), `LauncherActivity.java` (automatic first-run unpack of both bundled discs), and `web/app.js` (`HttpRangeFile` + `bundled-isos.json`).
- **Status:** Implemented and tested (`tests/test_build.py`).
