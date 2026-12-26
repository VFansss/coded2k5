# Compatibility

Tested edition: **Coded Arms (Europe) (`ULES-00124`, v1.00)**.

| Area | Windows | Web | Android | Notes |
| --- | --- | --- | --- | --- |
| Boot & Logos | Played (headless verified) | Built & verified | Built & verified | `NOW LOADING`, Konami logo, sound bank init |
| Opening Movie | Supported (Media Foundation) | Supported (WebCodecs) | Supported (MediaCodec) | `opening.pmf` |
| Title & Main Menu | Played (headless verified) | Built & verified | Built & verified | `PRESS START BUTTON`, `New Game / Load Game`, Name Entry, Terminal, BGM playing |
| 3D Gameplay & Level Progression | Played (headless verified) | Built & verified | Built & verified | Sector 01 & 02 3D rendering, combat, weapon fire, Gate exit & progression (`LV. 01/06` -> `LV. 02/06`) verified via `--autoplay` |
| Ending & Staff Roll Credits | Played (headless verified) | Built & verified | Built & verified | Sector Clear -> `ending.pmf` -> Staff Roll credits (`Wave Bank[6]` BGM) verified headless via `--debug-ending 1` |
| 3D GE Bezier Geometry | Implemented | Implemented | Implemented | GE `0x05` 4×4 bicubic Bezier tessellation (`patches/0020-ge-bezier.patch`) + per-frame TexFlush optimization (`patches/0021-ge-texflush-per-frame.patch`) |
| 60 FPS Mode | Implemented (preselected, `F5` live toggle) | Implemented (preselected, stage bar + Extra Options + `F5`) | Implemented (preselected, in-game pill + Launcher toggle) | True 60 FPS in menus and 3D levels via `g_system` + `ObjMgr+0x158/+0x15C` engine timescale (1.0x speed verified) |
| Smooth Aim | Implemented (Mouse + Right Stick) | Implemented (Mouse + Right Stick + Touch) | Implemented (Right Stick + Touch) | Direct yaw/pitch write, zoom-scaled, Invert Y aware |
| Unified FPS Touch | N/A | Implemented | Implemented | Auto-hides on physical gamepad/keyboard input |
| Save & Load (`CODED.ARM`) | Supported | Supported (IDBFS `/coded2k5/ms0`) | Supported (app storage + DocumentsProvider) | 5 slots `ULES00124000`–`004` |
| Debug Mode (Isolated Saves) | Implemented (`--debug` / `ms0_debug`) | Implemented (`?debug=1` / `/coded2k5/ms0_debug`) | Implemented (Launcher toggle / `ms0_debug`) | Keeps debug/test saves completely separate from player saves; desktop hotkeys `F6`–`F9` |
| E2EE Save Sync | Configured | Configured | Configured | Registered via `relay-save-now` PR #1 |
| Soundtrack Player | Core decoder implemented | Implemented (Web Audio) | Core decoder implemented | Clean-room Sony VAG ADPCM from player's `WaveData.bin` |
| Ad-hoc Multiplayer | Missing | Missing | Missing | Reports WLAN switch off; async multiplayer proposed in `docs/ASYNC_MULTIPLAYER.md` |
