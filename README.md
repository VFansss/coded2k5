![coded2k5 — Cross-platform PSP runtime for Coded Arms and Contagion](media/banner.svg)

[![Play in your browser](https://img.shields.io/badge/%E2%96%B6%20play-in%20your%20browser-19A868?style=for-the-badge)](https://vfansss.github.io/coded2k5/)
[![Play on Windows](https://img.shields.io/badge/play-Windows-0078D6?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/VFansss/coded2k5/releases)
[![Play on Android](https://img.shields.io/badge/play-Android-3DDC84?style=for-the-badge&logo=android&logoColor=black)](https://github.com/VFansss/coded2k5/releases)
![macOS & Linux incoming](https://img.shields.io/badge/macOS%20%26%20Linux-incoming-6E7681?style=for-the-badge)
[![Build from source](https://img.shields.io/badge/build-from%20source-E6AB27?style=for-the-badge)](BUILDING.md)
[![Touch controls](https://img.shields.io/badge/play-FPS%20touch%20%26%20aim-19A868?style=for-the-badge)](docs/TOUCH.md)
[![Async Multiplayer](https://img.shields.io/badge/multiplayer-monthly%20async-0D5C3A?style=for-the-badge)](docs/ASYNC_MULTIPLAYER.md)
[![Compatibility tracker](https://img.shields.io/badge/compatibility-tracker-0A2F1F?style=for-the-badge)](docs/COMPATIBILITY.md)

[![CI](https://github.com/VFansss/coded2k5/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/VFansss/coded2k5/actions/workflows/ci.yml)
[![License: AGPL-3.0-only](https://img.shields.io/badge/license-AGPL--3.0--only-19A868)](LICENSE)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![WebAssembly and WebGL 2](https://img.shields.io/badge/WebAssembly-WebGL%202-654FF0?logo=webassembly&logoColor=white)
![Dynamic JIT: WASM and ARM64](https://img.shields.io/badge/dynamic%20JIT-WASM%20%7C%20ARM64-654FF0)
![SDL3](https://img.shields.io/badge/SDL-3-1D4F91)
![Platforms: Web, Windows, Android](https://img.shields.io/badge/platforms-Web%20%7C%20Windows%20%7C%20Android-19A868)
![Original assets: 0 bytes](https://img.shields.io/badge/original%20assets-0%20bytes-18A838)

| Main Menu (`ASYNC ONLINE`) | Monthly Async Multiplayer |
| :---: | :---: |
| ![Coded Arms main menu with ASYNC ONLINE entry and 60 FPS ONLINE badge](media/screenshots/screenshot-1.png) | ![A.I.D.A. Async Online Network overlay showing monthly cycle, shared seed, and online toggle](media/screenshots/screenshot-2.png) |
| Sector 01 — 3D Combat (60 FPS) | Sector 01 — Procedural Arena |
| ![Coded Arms 3D combat with Assault_RFL muzzle flash, crosshair, and minimap](media/screenshots/screenshot-3.png) | ![Coded Arms 3D corridor with opt-keys, HUD, and minimap](media/screenshots/screenshot-4.png) |
| Coded Arms: Contagion (Bonus) — Title | Coded Arms: Contagion (Bonus) — Mission 1 |
| ![Coded Arms: Contagion title screen running in coded2k5](media/screenshots/screenshot-5.png) | ![Coded Arms: Contagion Mission 1 3D gameplay with volumetric lighting and wireframe minimap](media/screenshots/screenshot-6.png) |

*Screenshots of **coded2k5** running with user-supplied copies of Coded Arms (`ULES-00124`) and Coded Arms: Contagion (`ULES-00718`).*

# coded2k5

**coded2k5** is an open-source, cross-platform PSP runtime for ***Coded Arms*** (`ULES-00124` Europe / `ULUS-10019` USA) — with ***Coded Arms: Contagion*** (`ULES-00718` / `ULUS-10249`) included as a **lightly tested bonus** — running natively on **Windows**, **Web** (WebAssembly + WebGL 2), and **Android** (ARM64).

It features **60 FPS gameplay pacing**, **direct 1:1 Smooth Aim**, **Monthly Asynchronous Multiplayer** (shared procedural seeds and cross-player echoes), **unified FPS touch controls**, **E2EE Memory Card save sync**, and a built-in **soundtrack player**.

Zero bytes of copyrighted game data, assets, decryption keys, or translated game code are shipped in this repository or in any public release. Players supply their own legal PSP `.iso` image(s).

## Highlights

- **2-in-1 Dual-Game Runtime:** Load *Coded Arms* and *Coded Arms: Contagion* (lightly tested bonus) independently and pick which title to launch from a unified desktop, web, or Android launcher. Powered by the shared C++20 PSP host (`hell2k` submodule) and the MIT-licensed **Region JIT** (`src/jit/`), compiling whole MIPS functions to WebAssembly in browsers and ARM64 machine code on Android.
- **Monthly Asynchronous Multiplayer:** Optional online mode toggleable directly from the *Coded Arms* Main Menu (`ASYNC ONLINE`). Shares a rotating monthly set of procedural campaign seeds (`YYYY-MM`) so players traverse the same generated floors and encounter other players' **Death & Milestone Echoes** (showing their profile nickname and awarding `+10 HP` or an ammo pack when collected), with an unobtrusive `● ONLINE` indicator on the HUD.
- **60 FPS Pacing (Preselected Everywhere):** Runs 3D levels at 60 FPS with authentic 1.0× movement, jump, and reload timing while keeping menus at their native 30 FPS cadence, preselected across Windows, Web, and Android with an instant live toggle back to original framerate (`F5` / HUD pill / Extra Options).
- **Direct 1:1 Smooth Aim:** Replaces the original PSP face-button digital look with direct analog yaw/pitch control on **mouse** (pointer lock), **gamepad right stick**, and **touch drag**, automatically scaled by visor zoom and respecting Invert Y.
- **Unified FPS Touch Controls:** A single ergonomic dual-thumb FPS layout shared across Web and Android: movement is anchored strictly to the bottom-left virtual stick, dragging anywhere else outside the stick and buttons drives free-look Smooth Aim, and `FIRE` supports aim-while-firing alongside `JUMP`, `ZOOM`, `RLD`, `W-`/`W+`, `SELECT`, and `START`. Automatically switches to a clean menu pad outside gameplay and hides whenever a physical gamepad or keyboard is used.
- **Memory Card & E2EE Sync:** Reads *Coded Arms* (`PARAM.SFO` + `CODED.ARM`, including all 5 EU languages) and *Contagion* (`PARAM.SFO` + `PROFILE.SAV`) saves to display player progress, playtime, and Online Echoes stats with `+/-` comparison deltas. Supports ZIP backup/restore, Android's system Files app (`DocumentsProvider`), and end-to-end encrypted cross-device sync via `relay-save-now`.
- **Soundtrack Player:** Clean-room Sony VAG ADPCM decoder reading stereo BGM banks directly from the player's own `WaveData.bin`.

## Platforms

- **Release platforms:** **Windows** (x64), **Web** ([GitHub Pages](https://vfansss.github.io/coded2k5/)), and **Android** (ARM64).
- **Future platforms:** Linux and macOS native releases are planned for future versions.

## Controls

### FPS Gameplay

| Action | Keyboard & Mouse | Gamepad | Touch |
| --- | --- | --- | --- |
| Move & Strafe | `W` `A` `S` `D` | Left Stick | Bottom-left virtual stick |
| Smooth Aim | Mouse (click to lock) / Arrow keys | Right Stick | Drag anywhere outside stick & buttons |
| Fire (`R`) | Left Click / `Left Ctrl` | `RT` / `RB` | `FIRE` (supports aim-while-firing) |
| Jump (`L`) | `Space` | `LT` / `LB` | `JUMP` |
| Visor Zoom | Right Click / `Z` | D-Pad Up | `ZOOM` |
| Reload | `R` | D-Pad Down | `RLD` |
| Prev / Next Weapon | `Q` / `E` | D-Pad Left / Right | `W-` / `W+` |
| 3D Map / Pause | `Tab` or `M` / `Enter` | Back / Start | `SELECT` / `START` |

### Menus & Terminal

| Action | Keyboard | Gamepad | Touch |
| --- | --- | --- | --- |
| Navigate | Arrow keys / `W` `A` `S` `D` | D-Pad / Left Stick | D-Pad |
| Confirm | `Enter` / `Z` / `Space` | South (`A` / Cross) | `X` |
| Cancel / Back | `Backspace` / `X` / `Esc` | East (`B` / Circle) / North | `O` / `TR` |

## Documentation

- [BUILDING.md](BUILDING.md) — toolchain requirements, Android release signing, and all `build.py` commands
- [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) — tested areas per platform for *Coded Arms* and bonus *Contagion*
- [docs/ASYNC_MULTIPLAYER.md](docs/ASYNC_MULTIPLAYER.md) — monthly asynchronous multiplayer protocol, echoes, and server design
- [docs/SAVEDATA.md](docs/SAVEDATA.md) — `CODED.ARM`, `PROFILE.SAV`, and `PARAM.SFO` save format
- [docs/TOUCH.md](docs/TOUCH.md) — unified FPS touch layout specification
- [docs/FEATURES.md](docs/FEATURES.md) — feature list and implementation notes
- [docs/LEARNINGS.md](docs/LEARNINGS.md) — architectural decisions and port findings

## Legal & Licenses

*Coded Arms* and *Coded Arms: Contagion* are trademarks and copyrights of Konami Digital Entertainment. `coded2k5` is an independent, unofficial fan preservation project with zero affiliation with Konami or Sony.

| Scope | License |
| --- | --- |
| Everything not listed below | [AGPL-3.0-only](LICENSE) |
| `src/jit/` (Region JIT) | MIT (`src/jit/LICENSE`) |
| `web/storage.js` | MIT |
| Third-party components (`hell2k`, `PSPRecomp`, `SDL3`, etc.) | See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) |
