# Compatibility

Release platforms: **Windows (x64)**, **Web (GitHub Pages)**, and **Android (ARM64)**. Linux and macOS native releases are planned for future versions.

## Coded Arms (`ULES-00124` Europe / `ULUS-10019` USA)

Tested edition: **Coded Arms (Europe) (`ULES-00124`, v1.00)**.

| Area | Windows | Web | Android | Notes |
| --- | --- | --- | --- | --- |
| Boot & Logos | Played | Verified | Played | `NOW LOADING`, Konami logo, automatic system language detection (En/Fr/De/Es/It) |
| Opening & Ending Movies | Supported (Media Foundation) | Supported (WebCodecs) | Verified (MediaCodec) | `opening.pmf`, sector clear cutscenes, `ending.pmf` |
| Title & Main Menu | Played | Verified | Played | `PRESS START BUTTON`, `New Game / Load Game`, `ASYNC ONLINE` screen, Name Entry, Terminal, BGM playing |
| 3D Gameplay & Level Progression | Played | Verified | Played | 3D rendering, combat, weapon fire, Gate exit & progression (`LV. 01/06` -> `LV. 02/06`), Ending & Staff Roll verified |
| 3D GE Bezier Geometry | Verified | Verified | Verified | GE `0x05` 4×4 bicubic Bezier tessellation (`patches/0020-ge-bezier.patch`, coplanar Sector 01/02 floor seams fixed) + per-frame TexFlush optimization |
| 60 FPS Mode | Verified (preselected, `F5` live toggle) | Verified (preselected, stage bar + Extra Options + `F5`) | Played (preselected, HUD pill + Launcher toggle) | 60 FPS in 3D levels at authentic 1.0× speed (movement, jump, reload) with native 30 FPS menus |
| Smooth Aim | Verified (Mouse + Right Stick) | Verified (Mouse + Right Stick + Touch) | Played (Right Stick + Touch) | Direct yaw/pitch write, zoom-scaled, Invert Y aware |
| Unified FPS Touch | N/A | Verified | Played | Bottom-left stick movement, full-screen free-look outside stick/buttons, forced landscape on Android, auto-hides on physical input |
| Monthly Async Multiplayer | Implemented | Verified | Played | Rotating monthly campaign seeds (`YYYY-MM`), Death & Milestone Echoes with nicknames and +10 HP / ammo rewards, `● ONLINE` HUD badge (`coded2k5-async.sss-net.workers.dev`) |
| Save & Load (`CODED.ARM`) | Supported | Verified (IDBFS `/coded2k5/ms0`) | Played (app storage + `DocumentsProvider`) | 5 slots `ULES00124000`–`004`; accessible in Android Files/MiXplorer |
| E2EE Memory Card Sync | Implemented | Verified | Played (cross-device verified) | Rich `PARAM.SFO` progress/playtime/Echoes cards with `+/-` deltas + companion `PARAM.SFO` transfer via `relay-save-now` |
| Debug Mode (Isolated Saves) | Implemented (`--debug` / `ms0_debug`) | Implemented (`?debug=1` / `/coded2k5/ms0_debug`) | Implemented (Launcher toggle / `ms0_debug`) | Keeps debug/test saves completely separate from player saves; desktop hotkeys `F6`–`F9` |
| Soundtrack Player | Core decoder implemented | Verified (Web Audio) | Core decoder implemented | Clean-room Sony VAG ADPCM from player's `WaveData.bin` |
| Ad-hoc Multiplayer | Blocked cleanly | Blocked cleanly | Blocked cleanly | Original PSP WLAN menu entry plays an error chime and stays on the Main Menu |

## Coded Arms: Contagion (`ULES-00718` Europe / `ULUS-10249` USA) — Bonus (Lightly Tested)

> **Bonus title — lightly tested:** *Coded Arms: Contagion* (UE2/2.5 port, cleanly isolated in `src/game/contagion/`) is included as a playable bonus alongside *Coded Arms*. Boot, menus, tutorial, Mission 1 gameplay, and E2EE profile sync have been verified, while later campaign missions have not yet undergone a full playthrough.

Tested edition: **Coded Arms: Contagion (Europe) (`ULES-00718`, v1.00)**.

| Area | Windows | Web | Android | Notes |
| --- | --- | --- | --- | --- |
| Dual-Game Launcher | Implemented (`show_dual_launcher` + `--game`) | Verified (Dual OPFS ISO slots) | Played (Dual Launcher cards) | Load *Coded Arms* and *Contagion* ISOs separately and pick which title to play |
| Boot & Language Select | Played | Verified | Played | 3D background, flags, FMOD + `A_MENU_1.AT3` ATRAC3+ music (`sound=32767`) |
| Title & Profile Menus | Played | Verified | Played | `CODED ARMS: CONTAGION` Title Screen, `Create Profile` / `Load Profile` (`ULES00718PROFILE.P00/PROFILE.SAV`), `MAIN TERMINAL` |
| 3D Tutorial & Mission 1 | Played | Verified | Played | Tutorial completion and Mission 1 (`Plug In`) 3D rendering, HUD, minimap, weapon fire, `A_IND_01.AT3`–`03.AT3` BGM |
| Save & E2EE Sync | Implemented | Verified | Played | Separate Contagion Memory Card & Sync channel (`ms0_contagion`, `PROFILE.SAV` + `PARAM.SFO` summary) |
| Intro Movies (`PSMF_JK.PRX`) | Skipped cleanly | Skipped cleanly | Skipped cleanly | `jkPsmfPlayer` HLE (`src/game/contagion/contagion.cpp`) skips `KONAMI.PMF` straight to Title |
| Timing | Native UE2 DeltaTime | Native UE2 DeltaTime | Native UE2 DeltaTime | Single `sceDisplayWaitVblankStart` per frame (`0x08892FE8`), driven by PSP VTimer HLE at authentic 1.0× speed |
| Smooth Aim | Implemented (Mouse + Right Stick) | Implemented (Mouse + Right Stick + Touch) | Played (Right Stick + Touch) | Direct UE2 camera write (`*0x08C93B70 + 0x1F0/+0x1F4`, `player_in_control` verified) in `src/game/contagion/contagion_state.cpp` |
