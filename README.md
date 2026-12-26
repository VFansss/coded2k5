![coded2k5 banner](media/banner.svg)

# coded2k5

**coded2k5** is an open-source, cross-platform PSP runtime for *Coded Arms* (Europe, `ULES-00124`) running natively on **Windows**, **Web** (WebAssembly + WebGL 2), and **Android** (ARM64), with **60 FPS pacing**, **direct 1:1 Smooth Aim**, **unified FPS touch controls**, **E2EE Memory Card save sync**, and a built-in **soundtrack player**.

Zero bytes of copyrighted game data, assets, decryption keys, or translated game code are shipped in this repository or in any public release. Players supply their own legal *Coded Arms* ISO.

![Coded Arms Title Screen running on coded2k5](media/screenshots/title.png)

## Highlights

- **Cross-Platform Runtime:** Shared C++20 PSP host (`hell2k` submodule) paired with the MIT-licensed **Region JIT** (`src/jit/`), compiling whole MIPS functions to WebAssembly in browsers and ARM64 machine code on Android.
- **60 FPS Pacing (Preselected Everywhere):** Runs the host display, menus, and camera aim loop at 60 Hz (`59.94 Hz` PSP cadence) by default on Windows, Web, and Android, while preserving authentic in-level movement physics.
- **Direct 1:1 Smooth Aim:** Replaces the original PSP face-button digital look with direct analog yaw/pitch control on **mouse** (pointer lock), **gamepad right stick**, and **touch drag**, automatically scaled by visor zoom and respecting Invert Y.
- **Unified FPS Touch Controls:** A single ergonomic dual-thumb FPS layout (left virtual analog stick, right-half touch-drag Smooth Aim, aim-while-firing on `FIRE`, plus `JUMP`, `ZOOM`, `RLD`, weapon swap, `MAP`, `PAUSE`) shared across Web and Android. Automatically switches to a clean menu pad outside gameplay and auto-hides whenever a physical gamepad or keyboard is used.
- **Memory Card & E2EE Sync:** Parses all 5 *Coded Arms* save slots (`CODED.ARM` + `PARAM.SFO`), supports ZIP backup/restore, and syncs end-to-end encrypted saves across Windows, Web, and Android via `relay-save-now`.
- **Soundtrack Player:** Clean-room Sony VAG ADPCM decoder reading stereo BGM banks directly from the player's own `WaveData.bin`.

## Controls

### FPS Gameplay

| Action | Keyboard & Mouse | Gamepad | Touch |
| --- | --- | --- | --- |
| Move & Strafe | `W` `A` `S` `D` | Left Stick | Left Virtual Stick |
| Smooth Aim | Mouse (click to lock) / Arrow keys | Right Stick | Drag right half of screen |
| Fire (`R`) | Left Click / `Left Ctrl` | `RT` / `RB` | `FIRE` (supports aim-while-firing) |
| Jump (`L`) | `Space` | `LT` / `LB` | `JUMP` |
| Visor Zoom | Right Click / `Z` | D-Pad Up | `ZOOM` |
| Reload | `R` | D-Pad Down | `RLD` |
| Prev / Next Weapon | `Q` / `E` | D-Pad Left / Right | `W-` / `W+` |
| 3D Map / Pause | `Tab` or `M` / `Enter` | Back / Start | `MAP` / `PAUSE` |

### Menus & Terminal

| Action | Keyboard | Gamepad | Touch |
| --- | --- | --- | --- |
| Navigate | Arrow keys / `W` `A` `S` `D` | D-Pad / Left Stick | D-Pad |
| Confirm | `Enter` / `Z` / `Space` | South (`A` / Cross) | `X` |
| Cancel / Back | `Backspace` / `X` / `Esc` | East (`B` / Circle) / North | `O` / `TR` |

## Documentation

- [BUILDING.md](BUILDING.md) — toolchain requirements and all `build.py` commands
- [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) — tested areas per platform
- [docs/SAVEDATA.md](docs/SAVEDATA.md) — `CODED.ARM` & `PARAM.SFO` save format
- [docs/TOUCH.md](docs/TOUCH.md) — unified FPS touch layout specification
- [docs/FEATURES.md](docs/FEATURES.md) — feature list and implementation notes
- [docs/LEARNINGS.md](docs/LEARNINGS.md) — architectural decisions and port findings
- [docs/ASYNC_MULTIPLAYER.md](docs/ASYNC_MULTIPLAYER.md) — asynchronous multiplayer proposal

## Legal & Licenses

*Coded Arms* is a trademark and copyright of Konami Digital Entertainment. `coded2k5` is an independent, unofficial fan preservation project with zero affiliation with Konami or Sony.

| Scope | License |
| --- | --- |
| Everything not listed below | [AGPL-3.0-only](LICENSE) |
| `src/jit/` (Region JIT) | MIT (`src/jit/LICENSE`) |
| `web/storage.js` | MIT |
| Third-party components (`hell2k`, `PSPRecomp`, `SDL3`, etc.) | See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) |
