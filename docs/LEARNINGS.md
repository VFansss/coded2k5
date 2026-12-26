# Learnings

Hard-won lessons and architectural decisions for **coded2k5** (*Coded Arms*, PSP, Europe `ULES-00124`).

## Architectural decisions

### Shared PSP host via `hell2k` submodule + Region JIT (**Important**, **Reusable**)
- **Decision:** Link `src/third_party/hell2k` (pinned to `497445af`) as `hell2k_host` with ordered patches in `patches/`, and use `bomb2k5`'s MIT-licensed Region JIT (`src/jit/`) instead of `hell2k`'s block-based PSP-V-JIT.
- **Reason:** Inspecting `PSP_GAME/SYSDIR/BOOT.BIN` of *Coded Arms* (`ULES-00124`) confirmed it is a single unencrypted relocatable PRX module (`Coded_Arms`, `.text` 2.28 MB, 201 imports across 24 libraries) with **no code overlays**. Region JIT compiles whole functions (loops with `br_table` and direct forward branches) to both WebAssembly and ARM64 from one translator, achieving full speed on 3D titles (`bomb2k5`) where per-block JIT fell back frequently to the interpreter.

### Target edition: Europe `ULES-00124` (**Important**)
- **Decision:** Primary target is *Coded Arms (Europe) (En,Fr,De,Es,It)* (`ULES-00124`, v1.00, ISO SHA-256 `1f62f4056c2d9698f819ca73237b0c7504d83cb9a80e9c87d66567870c57ade1`).
- **Note:** `PSPRecomp-Research` documented the USA edition (`ULUS-10019`), whose `.text` size is `0x22C740` vs EU's `0x23322C`. All memory addresses for hooks (player yaw/pitch, frame rate, in-control state) must be located and byte-verified for `ULES-00124` rather than copied blindly from `ULUS-10019`.

## Confirmed facts (`ULES-00124`)

- `UMD_DATA.BIN`: `ULES-00124|18AF588988526506|0001|G`
- `PARAM.SFO`: `DISC_ID=ULES00124`, `DISC_VERSION=1.00`, `TITLE=CODED ARMS`, `PSP_SYSTEM_VER=1.50`
- `BOOT.BIN`: plain unencrypted PRX ELF (`e_type=0xFFA0`), module name `Coded_Arms`, `entry=0x1E2F40` (`0x089E6F40` at base `0x08804000`), `.text` `0x000000..0x23322C`, `.sceStub.text` `0x23322C..0x233874`, `memsz=0x165E260`
- Archives: `MAIN.ARC`, `DG.ARC`, `CASTEST.ARC` (magic `KCEO`)
- Sound banks: `WaveData.bin`, `SeData.bin`, `TrSeData.bin` (magic `KSS `)
- Movies: `opening.pmf`, `entry.pmf`, `ending.pmf`, `sector00.pmf`, `sector01.pmf` (magic `PSMF`)
