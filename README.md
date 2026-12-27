![coded2k5 banner](media/banner.svg)

# coded2k5

**coded2k5** is an open-source, cross-platform PSP runtime for ***Coded Arms*** (`ULES-00124` Europe / `ULUS-10019` USA) — with ***Coded Arms: Contagion*** (`ULES-00718` / `ULUS-10249`) included as a **lightly tested bonus** — running natively on **Windows**, **Web** (WebAssembly + WebGL 2), and **Android** (ARM64).

It features **60 FPS gameplay pacing**, **direct 1:1 Smooth Aim**, **Monthly Asynchronous Multiplayer** (shared procedural seeds and cross-player echoes), **unified FPS touch controls**, **E2EE Memory Card save sync**, and a built-in **soundtrack player**.

Zero bytes of copyrighted game data, assets, decryption keys, or translated game code are shipped in this repository or in any public release. Players supply their own legal PSP `.iso` image(s).

![Coded Arms Title Screen running on coded2k5](media/screenshots/title.png)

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
