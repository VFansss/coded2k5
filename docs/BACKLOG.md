# Backlog

- Calibrate *Coded Arms* (2005) 60 FPS jump impulse/gravity so jump height at 60 FPS matches original 20 FPS physics (walk speed and reload are already 1.0x).
- Reverse-engineer Konami's `CODED.ARM` obfuscation/checksum block (`0x1AB4..`) to display collected weapons and cleared sectors directly in the Memory Card UI alongside `PARAM.SFO` progress.
- Investigate the yellow floor/effect stripe rendering in *Coded Arms* Sector 01 (Base) under GLES/OpenGL.
- Optionally hide or silence the *Multiplayer* entry in the main menu until async multiplayer is active.
- Add Linux and macOS CI/release jobs once desktop targets are verified on those platforms.
- Implement the asynchronous multiplayer server (weekly rotating seed pool + non-invasive Death-Echoes + `CODED_ASYNC.JSON` sidecar) described in `docs/ASYNC_MULTIPLAYER.md`.
