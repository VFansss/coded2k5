# Compatibility

Tested edition: **Coded Arms (Europe) (`ULES-00124`, v1.00)**.

| Area | Windows | Web | Android | Notes |
| --- | --- | --- | --- | --- |
| Boot & Logos | Played (headless verified) | Built & verified | Built & verified | `NOW LOADING`, Konami logo, sound bank init |
| Opening Movie | Supported (Media Foundation) | Supported (WebCodecs) | Supported (MediaCodec) | `opening.pmf` |
| Title & Main Menu | Played (headless verified) | Built & verified | Built & verified | `PRESS START BUTTON`, `New Game / Load Game`, BGM playing |
| 3D GE Bezier Geometry | Implemented | Implemented | Implemented | GE `0x05` 4×4 bicubic Bezier tessellation (`patches/0020-ge-bezier.patch`) |
| 60 FPS Mode | Implemented (preselected) | Implemented (preselected) | Implemented (preselected) | 60 Hz host pacing + 60 FPS menus; authentic in-level physics |
| Smooth Aim | Implemented (Mouse + Right Stick) | Implemented (Mouse + Right Stick + Touch) | Implemented (Right Stick + Touch) | Direct yaw/pitch write, zoom-scaled, Invert Y aware |
| Unified FPS Touch | N/A | Implemented | Implemented | Auto-hides on physical gamepad/keyboard input |
| Save & Load (`CODED.ARM`) | Supported | Supported (IDBFS `/coded2k5/ms0`) | Supported (app storage + DocumentsProvider) | 5 slots `ULES00124000`–`004` |
| E2EE Save Sync | Configured | Configured | Configured | Registered via `relay-save-now` PR #1 |
| Soundtrack Player | Core decoder implemented | Implemented (Web Audio) | Core decoder implemented | Clean-room Sony VAG ADPCM from player's `WaveData.bin` |
| Ad-hoc Multiplayer | Missing | Missing | Missing | Reports WLAN switch off; async multiplayer proposed in `docs/ASYNC_MULTIPLAYER.md` |
