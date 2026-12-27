# Building coded2k5

All builds go through `build.py` (Python 3 standard library only, no WSL2, no Bash). Run `py build.py` on Windows or `python3 build.py` on macOS and Linux to open the interactive menu, or pass a command directly.

Official release targets are **Windows (x64)**, **Web (GitHub Pages)**, and **Android (ARM64)**. Native **Linux** and **macOS** presets are present for local development and planned for future releases.

## Requirements

- Python 3.11+
- Git
- CMake 3.24+ and Ninja
- C++20 compiler (MinGW-w64 GCC or MSVC on Windows, GCC/Clang on Linux, Xcode Clang on macOS)
- Web target: Emscripten (`emsdk`) and Node.js
- Android target: Android SDK (API 35+, NDK 28+) and JDK 21
- Async multiplayer server: Bun 1.4+ (and Wrangler for Cloudflare Workers deploy)

Run `py build.py install tools` to check for missing tools, and `py build.py project info` to print detected versions.

## Commands

### Build
- `build.py build windows` / `linux` / `macos` — release native build and package in `dist/<system>/`
- `build.py build windows-debug` / `linux-debug` / `macos-debug` — debug native build
- `build.py build web` — WebAssembly build and web portal in `dist/web/`
- `build.py build android` — release Android APK in `dist/android/` (`--abis arm64-v8a` by default)
- `build.py build android-debug` — debug Android APK in `dist/android-debug/`
- `build.py build windows-private` / `linux-private` / `macos-private` — **(! Do not redistribute)** native build in `private/<system>-private/` with **both** *Coded Arms* and *Coded Arms: Contagion* bundled (errors if either ISO is missing from `.references/`)
- `build.py build web-private` — **(! Do not redistribute)** web portal in `private/web-private/` with both ISOs bundled for HTTP Range streaming
- `build.py build android-private` — **(! Do not redistribute)** Android APK (`DO-NOT-REDISTRIBUTE-*.apk`) in `private/android-private/` with both discs bundled in APK assets (auto-unpacked on first launch)

### Run
- `build.py run windows` / `linux` / `macos` — run the built native executable
- `build.py run windows-private` / `linux-private` / `macos-private` — **(! Do not redistribute)** run the private native build from `private/<system>-private/`
- `build.py run headless` — boot your own Coded Arms ISO in `.references/` without a window
- `build.py run headless-web` — run the headless runner in Node.js (WebAssembly)
- `build.py run web` — serve `dist/web/` locally with COOP/COEP headers
- `build.py run web-private` — **(! Do not redistribute)** serve `private/web-private/` locally with COOP/COEP + HTTP Range headers
- `build.py run server` — run the local monthly async multiplayer server and `/monitor` dashboard (Bun)

### Check
- `build.py check legal [paths...]` — verify no copyrighted game data or generated code is present
- `build.py check python` — run Python unit tests
- `build.py check cpp` — build and run C++ tests via CTest
- `build.py check web` — build and run the WebAssembly Region JIT tests in Node.js
- `build.py check server` — run the async multiplayer server & monitor test suite (Bun)

### Project & Chains
- `build.py project info` — show detected toolchain and presets
- `build.py project icons` — regenerate Windows and Android icons from `media/logo.svg`
- `build.py project bump-patch` / `bump-minor` — increment `VERSION`
- `build.py chain check-all` — run legal, Python, and C++ checks
- `build.py chain build-run-windows` / `build-run-linux` / `build-run-macos` / `build-run-web` — build and launch in one step
- `build.py chain for-testing` / `for-release` / `for-private` — batch groups from `config/build-for.json` (`for-private` builds all private targets into `private/` and is never published)

## Android release signing

Every public Android release APK must be signed with the same key so updates preserve player saves. Keep the keystore strictly outside git with an offline backup.

- **Local builds (`build android` and `build android-private`):** place `coded2k5-release.jks` and `signing.properties` in `~/.coded2k5-signing/` with `coded2k5.android.keystore.path`, `coded2k5.android.keystore.password`, `coded2k5.android.key.alias`, and `coded2k5.android.key.password`. The matching uppercase `_`-separated environment variables override the file.
- **GitHub Actions (`release.yml`):** configure repository secrets `CODED2K5_ANDROID_KEYSTORE_BASE64`, `CODED2K5_ANDROID_KEYSTORE_PASSWORD`, `CODED2K5_ANDROID_KEY_ALIAS`, and `CODED2K5_ANDROID_KEY_PASSWORD`.
