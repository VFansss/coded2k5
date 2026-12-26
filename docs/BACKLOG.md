# Backlog

- Reverse-engineer Konami's `CODED.ARM` obfuscation/checksum block (`0x1AB4..`) to display collected weapons and cleared sectors directly in the Memory Card UI alongside `PARAM.SFO` progress.
- Investigate the yellow floor/effect stripe rendering in *Coded Arms* Sector 01 (Base) under GLES/OpenGL.
- Add Linux and macOS CI/release jobs once desktop targets are verified on those platforms.
- Deploy `server/` to Cloudflare Workers (`wrangler deploy` + `MONITOR_TOKEN` secret) so the public `asyncUrl` endpoint is live for remote players.
