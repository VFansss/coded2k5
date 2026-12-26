# Learnings

Hard-won lessons and architectural decisions for **coded2k5** (*Coded Arms*, PSP, Europe `ULES-00124`).

## Architectural decisions

### Shared PSP host via `hell2k` submodule + Region JIT (**Important**, **Reusable**)
- **Decision:** Link `src/third_party/hell2k` (pinned to `497445af`) as `hell2k_host` with ordered patches in `patches/`, and use `bomb2k5`'s MIT-licensed Region JIT (`src/jit/`) instead of `hell2k`'s block-based PSP-V-JIT.
- **Reason:** Inspecting `PSP_GAME/SYSDIR/BOOT.BIN` of *Coded Arms* (`ULES-00124`) confirmed it is a single unencrypted relocatable PRX module (`Coded_Arms`, `.text` 2.28 MB, 201 imports across 24 libraries) with **no code overlays**. Region JIT compiles whole functions (loops with `br_table` and direct forward branches) to both WebAssembly and ARM64 from one translator, achieving full speed on 3D titles where per-block JIT falls back frequently to the interpreter.

### Target edition: Europe `ULES-00124` + USA `ULUS-10019` (**Important**)
- **Decision:** Primary target is *Coded Arms (Europe) (En,Fr,De,Es,It)* (`ULES-00124`, v1.00, ISO SHA-256 `1f62f4056c2d9698f819ca73237b0c7504d83cb9a80e9c87d66567870c57ade1`), with automatic byte-verified fallback support for USA (`ULUS-10019`).
- **Verified offsets:** EU `.text` is shifted `+0x198` (`0x23322C` vs US `0x22C740`) and `.bss` is shifted `+0xA880` relative to US:
  - `System_SetFrameInterval`: EU `0x08879FF8` / US `0x08879E60`
  - `Player_StateMain`: EU `0x0889C8E8` / US `0x0889C750`
  - `g_system`: EU `0x09BD2004` / US `0x09BC7784`
  - `g_players`: EU `0x09BD38F4` / US `0x09BC9074` (`+0x51C` yaw rad, `+0x524` pitch rad ±1.309f)
  - `g_gameScene`: EU `0x09BEDA08` / US `0x09BE3188`
  - `kRadarTask`: EU `0x09BEDCB4` / US `0x09BE3434`

## Runtime bring-up lessons (`patches/0017`–`0020`)

### 1. User callbacks & UMD notification (`patches/0017-callbacks-and-umd.patch`) (**Reusable**)
- **Symptom:** Coded Arms hung after 3 display flips waiting for UMD readiness.
- **Root cause:** `hell2k` stubbed `sceUmdRegisterUMDCallBack` and never delivered real MIPS user callbacks during `sceKernelCheckCallback` / `*CB` wait syscalls.
- **Fix:** Implement real MIPS callback invocation and immediately deliver UMD state `0x22` (`PSP_UMD_PRESENT | PSP_UMD_READY`) on `sceUmdActivate`.

### 2. Async I/O timing race on font loading (`patches/0018-async-io-timing.patch`) (**Reusable**)
- **Symptom:** Secondary font task dereferenced `0x3D000000` (uninitialized pointer) during boot.
- **Root cause:** Instant 0-latency `sceIoOpenAsync` / `sceIoReadAsync` caused a secondary loading thread to outrun the master font initializer.
- **Fix:** Model realistic UMD async completion latency (4 ms open + 8 MB/s read), matching PPSSPP's async I/O timing.

### 3. MPEG ringbuffer drain without decoder (`patches/0019-mpeg-drain-without-decoder.patch`) (**Reusable**)
- **Symptom:** `opening.pmf` `readThread` busy-spun on `sceMpegRingbufferAvailableSize == 0` and deadlocked when no H.264/ATRAC3+ movie decoder was attached.
- **Fix:** Drain both video and audio queues when no decoder is attached, and yield 500 us in `coded_arms.cpp` when the ringbuffer is full.

### 4. GE bicubic Bezier patch tessellation (`patches/0020-ge-bezier.patch`) (**Reusable**)
- **Symptom:** Cyber-grid and curved geometry in Coded Arms uses GE command `0x05` (4x4 bicubic Bezier patches).
- **Fix:** Implement clean-room GE `0x05` Bezier tessellation in both the software renderer and GL/WebGL2/GLES3 backend.

### 5. True 60 FPS in-level via `ObjMgr` timescale (`+0x158` / `+0x15C` / `+0x160`) (**Important**, **Reusable**)
- **Finding:** Forcing only `g_system + 0x10 = 1` (the PPSSPP 60 FPS cheat) makes menus 60 FPS cleanly but accelerates 3D gameplay 3x because `ObjMgr` computes `ObjMgr + 0x158 = 30.0f / fps` (`1.5f` at 20 FPS), `ObjMgr + 0x15C = fps / 30.0f` (`0.6667f` at 20 FPS), and **`ObjMgr + 0x160 = (30.0f / fps)^2`** (`2.25f` at 20 FPS, used directly by player gravity `0.26f * ObjMgr+0x160` at `0x08887100`). Leaving `+0x160` at `2.25f` caused 9x gravity at 60 FPS (`max_dy = 3.99` instead of `29.925`).
- **Solution:** `apply_frame_rate()` updates `g_system` (`+0x10 = 1`, `+0x0C = 60`, `+0x08 = 60.0f`) and all three `g_objMgr` timescale fields (`+0x158 = 0.5f`, `+0x15C = 2.0f`, `+0x160 = 0.25f`) live every frame, and cleanly restores `interval = 3 / 20 FPS / 1.5f / 0.6667f / 2.25f` when toggled back to Original mode in-game.
- **Verification:** Measured in Sector 01 headless at a full 60 flips/sec: walk speed is 43.9 units/sec (vs 43.2 at 20 FPS) and jump height is `max_dy = 27.985` over 0.97s (vs `29.925` over 1.00s at 20 FPS — authentic 1.0x physics).
- **Mobile flip-rate adaptation:** If a device runs below 60 flips/sec (e.g. 30–45 FPS) while `dt` is fixed at `0.5f`, jump height stays right (`dt^2 / dt^2 = 1`) while jump duration, reload, and walking all slow down proportionally. `Session::frame()` measures real display flips/sec over a 250 ms rolling window (resetting cleanly on mode toggles and gameplay entry) and passes the achieved flip rate to `apply_frame_rate()`, keeping physics 1.0x real-time across `[20, 60]` FPS.

### 5b. PMF video decoded directly to VRAM under OpenGL/GLES/WebGL2 (`patches/0023-ge-cpu-wrote-gl-sync.patch`) (**Reusable**)
- **Symptom:** *Coded Arms* `.pmf` cutscenes (`opening.pmf`, `entry.pmf`, `sector*.pmf`) rendered black under OpenGL/GLES/WebGL2 even though `AndroidMovieDecoder` / `SystemMovieDecoder` decoded H.264 frames successfully and software rendering showed them.
- **Root cause:** *Coded Arms* decodes H.264 frames via `sceMpegAvcDecode` directly into VRAM (`0x04088000` / `0x04000000`) and then binds that VRAM address as a 512x512 `GU_PSM_8888` texture for a full-screen `GU_SPRITES` draw. Because `Ge::cpu_wrote()` only updated software `vram_pages_` and never notified `GeGl`, `GeGl::is_gpu_target()` stayed true for the previous GPU framebuffer `Surface` and sampled stale black pixels instead of the decoded video.
- **Fix:** Call `gl_->after_transfer(...)` and set `state_dirty_ = true` inside `Ge::cpu_wrote()` for VRAM writes, and re-upload VRAM in `GeGl::surface_for_draw()` if reusing a surface whose rows were all retired.

### 5c. Skip Intro 0-frame movie close deadlock (`patches/0024-mpeg-fast-drain-skip-intro.patch` + `SkipMovieDecoder`) (**Reusable**)
- **Symptom:** Enabling `Skip Intro` (or running on a platform without an H.264 decoder) caused *Coded Arms* to hang forever on a black screen right after the Konami logo while `readThread` spun at EOF (`0x08924514`) burning the full CPU budget (~40 FPS).
- **Root cause:** The caller of `MovieUpdate()` at EU `0x08922550` checks `if (s0->frames_decoded_count <= 0) skip state = 6;` (`lw v0, 332(s0); blez v0, 0x08922564`). When `movie_decoder == nullptr`, `sceMpegAvcDecode` never sets `iNum = 1`, so `frames_decoded_count` stays `0` and the game refuses to close the finished movie forever. Compounding this, `main.cpp` previously persisted `skip_intro=1` to `settings.ini` without clearing it when omitted on relaunch.
- **Fix:** Attach `SkipMovieDecoder` (in `src/game/session.cpp`), which decodes a single black frame (`iNum = 1`, incrementing `frames_decoded_count` to `1`) and immediately marks itself failed so `patches/0024-mpeg-fast-drain-skip-intro.patch` drains all remaining ringbuffer packets at once. `opening.pmf` now closes cleanly straight to the Title Screen in under a second across all platforms (including Linux/macOS/Windows-N builds without a system H.264 decoder). Explicit `--skip-intro-mode 0|1` flags ensure Android Launcher settings always override `settings.ini` in both directions.

### 6. `WaveData.bin` KSS Wave Link Data format
- **Finding:** `WaveData.bin` uses header magic `KSS ` with a bank table at `+0x40`. Banks 1–5 (`cnt == 2`, 1.0–1.8 MB each) are stereo Sony VAG ADPCM BGM tracks, decoded cleanly by both `src/core/kss_player.cpp` and `web/kss_music.js`.

### 7. Per-frame GE `kTexFlush` optimization (`patches/0021-ge-texflush-per-frame.patch`) (**Reusable**)
- **Finding:** Coded Arms submits up to ~423 small GE display lists per frame in menus/UI and ~150+ lists per frame in 3D levels. Resetting `tex_flushed_this_list_` at the start of every `Ge::run_list()` caused `kTexFlush` to increment `texture_epoch_` hundreds of times per frame, re-hashing every cached texture on every list.
- **Fix:** Keep `tex_flushed_this_list_` scoped to `Ge::new_frame()` (once per display flip), while `block_transfer()` continues to bump `texture_epoch_` immediately on VRAM writes. Also enable JIT by default on x86_64 (`pspvjit`) and limit synchronous `sceIoRead` seek delay in `src/game/coded_arms.cpp` to reads `>= 4096` bytes.
- **Result:** Headless 3D Sector 01 progression (`LV. 01/06` -> `LV. 02/06`, >1.3M tris/sec software rendered) dropped from ~15.1 ms/frame to ~13.6 ms/frame average.

## Confirmed disc facts (`ULES-00124`)

- `UMD_DATA.BIN`: `ULES-00124|18AF588988526506|0001|G`
- `PARAM.SFO`: `DISC_ID=ULES00124`, `DISC_VERSION=1.00`, `TITLE=CODED ARMS`, `PSP_SYSTEM_VER=1.50`
- `BOOT.BIN`: plain unencrypted PRX ELF (`e_type=0xFFA0`), module name `Coded_Arms`, `entry=0x1E2F40` (`0x089E6F40` at base `0x08804000`), `.text` `0x000000..0x23322C`, `.sceStub.text` `0x23322C..0x233874`, `memsz=0x165E260`
- Archives: `MAIN.ARC`, `DG.ARC`, `CASTEST.ARC` (magic `KCEO`)
- Sound banks: `WaveData.bin`, `SeData.bin`, `TrSeData.bin` (magic `KSS `)
- Movies: `opening.pmf`, `entry.pmf`, `ending.pmf`, `sector00.pmf`, `sector01.pmf` (magic `PSMF`)

### 8. *Coded Arms: Contagion* (`ULES-00718`, UE2/2.5 `CA2`) architecture & HLE (**Reusable**)
- **Finding:** *Coded Arms: Contagion* is built on Unreal Engine 2 / 2.5 (Creat Studios) with FMOD + ATRAC3+ (`A_MENU_1.AT3`). Its `BOOT.BIN` is a single unencrypted relocatable PRX ELF (`module->name == "CA2"`, `memsz=0x4B2180`, `.text=0x375FEC`, entry `0x08B79F10`, no code overlays — compatible with the MIT Region JIT).
- **Critical fixes:**
  1. **Whole-file read clamp (`patches/0022-io-clamp-read-to-file-size.patch`):** Contagion calls `sceIoRead(fd, dst, 0x10000000)` to read until EOF. Without clamping `to_read` to the remaining file size before `raw_pointer()`, `hell2k`'s `io.cpp` rejected the read with `BADF`, causing `STARTUP ERROR: Error code: 50`. (`web_read` already clamped to `file.size - position`.)
  2. **VTimer HLE (`src/game/contagion/contagion.cpp`):** UE2's `appSeconds()` relies on PSP VTimers (`sceKernelCreate/Delete/Start/Stop/Set/GetVTimer*`) and `sceRtcGetAccumulativeTime`. Implementing them over `kernel().clock_us()` gives native delta-time 60 FPS pacing at 1.0× speed.
  3. **`jkPsmfPlayer` (`PSMF_JK.PRX`):** Returning `0x80000001` from `jkPsmfPlayer::0x235D8787` cleanly skips `KONAMI.PMF` straight to the Title Screen without hanging on `_DiskStateOut`.
  4. **Code separation:** Keeping Contagion isolated in `src/game/contagion/` prevented Coded Arms 1's `sleep_before_read` workaround from stalling Contagion's boot.
  5. **Direct UE2 Camera Smooth Aim (`ULES-00718`):** Static pointer `g_player = 0x08C93B70` is `0` in menus and points to the active Player object in 3D missions (`player + 0x1F0` = yaw float32 radians, `+0x1F4` = pitch float32 radians). Writing directly rotates both the 3D view and minimap smoothly at 60 FPS, and `g_player != 0` accurately toggles FPS touch controls / mouse pointer lock.
  6. **Native 60 FPS loop:** Disassembly at `0x08892FE8` confirms Contagion calls `sceDisplayWaitVblankStart` once per frame with `sceDisplaySetFrameBuf(..., sync=0)` — no 30 FPS frame-interval cap, so hardware-accelerated GPUs run at full 60 FPS naturally.
