# Third-party licenses

`coded2k5` is licensed under AGPL-3.0-only (see `LICENSE`), with `src/jit/` under the MIT license.

## hell2k

- Upstream: https://github.com/VFansss/hell2k
- License: AGPL-3.0-only (with MIT parts in `src/jit/`)
- Used as: Git submodule `src/third_party/hell2k`, linked as `hell2k_host`, and web portal assets (`portal.css`, `coi-serviceworker.js`, `memory_card.js`, `webcodecs_video.js`). See `THIRD_PARTY_LICENSES-hell2k.md` for its own transitive dependencies (PSPRecomp, SDL3, psp-web-recomp, etc.).

## bomb2k5 (Region JIT and build patterns)

- Upstream: https://github.com/VFansss/bomb2k5
- License: `src/jit/` is MIT; host patches and build system are AGPL-3.0-only.
- Used as: `src/jit/` (Region JIT WebAssembly & ARM64 translator), `patches/` (ordered patches for `hell2k`), and `build.py` / `tools/` structure.

```text
MIT License

Copyright (c) 2026 VFansss

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## PSPRecomp-Research

- Upstream: https://github.com/SaintlySinnerA1/PSPRecomp-Research
- License: MIT
- Used as: Reference documentation for Coded Arms engine internals (`profiles/codedarms/`), BEZIER patch rendering, player yaw/pitch camera memory offsets, and in-control state rules.

```text
MIT License

Copyright (c) 2026 SaintlySinnerA1

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
