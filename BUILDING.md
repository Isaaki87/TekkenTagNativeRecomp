# Building TekkenTagNativeRecomp (Windows x64)

The build regenerates every game-derived component from **your own ISO** and then compiles the engine. No game data, translated code,
profiles or prebuilt objects are taken from this repository or downloaded.

## 1. Toolchain (pinned versions)

| Tool | Version | Notes |
|---|---|---|
| Python | 3.10+ | `py.exe` launcher; standard library only |
| CMake | ≥ 3.22 (tested 4.4.4) | on `PATH` |
| Ninja | ≥ 1.11 (tested 1.13.2) | on `PATH` |
| LLVM/Clang | **23.1.4**, revision `7a941dfb` | `C:\Program Files\LLVM`; exact `clang++.exe` SHA-256 in `engine/toolchain-required.json` |
| Visual Studio 2022 Build Tools | MSVC 14.44.35207, Windows SDK 10.0.26100.0 | C++ toolset and SDK (headers/libs for Clang's MSVC target) |
| SDL | 2.30.0 (`SDL2-devel-2.30.0-VC.zip`) | official release |
| wgpu-native | v29.0.1.1 (`wgpu-windows-x86_64-msvc-release.zip`) | official release |

`engine/dependencias.json` lists the official download URLs, sizes and integrity data of these components. Do not upgrade them for a
reproducible build: `engine/preflight.py` rejects any other Clang binary or dependency hash.

Dependency folder layout (passed with `--deps`):
```
<deps>/SDL2-2.30.0/include/  <deps>/SDL2-2.30.0/lib/x64/{SDL2.lib,SDL2.dll}
<deps>/wgpu-windows/include/webgpu/{webgpu.h,wgpu.h}  <deps>/wgpu-windows/lib/{wgpu_native.dll,wgpu_native.dll.lib}
```

## 2. Generate and build the engine

```
set TTNR_WORKSPACE=C:\ttnr-work
set TTNR_DEPS=C:\ttnr-deps
py -3 -I -B engine\pipeline.py prepare --iso "C:\my-disc\TTT.iso" --work C:\ttnr-work --deps C:\ttnr-deps --pgo
py -3 -I -B engine\pipeline.py verify  --work C:\ttnr-work --deps C:\ttnr-deps
```

Keep the work folder outside the source tree and reserve about 10 GiB. Stages (all cached by content hash, so a restart resumes):

| Stage | What happens |
|---|---|
| `iso`, `elf` | ISO identity (size, serial, revision, SHA-256) checked; ELF `SLUS_200.01` extracted and verified |
| `tools` | ps2-web-recomp generators (`eerecomp`, `vurecomp`) built from the snapshots in `engine/herramientas/genesis/` |
| `ee0`, `explora` | first EE translation and runtime exploration to discover code entry points |
| `ee` | final EE translation into `unit_*.cpp` (game-derived, local only) |
| `recipes` | E2 and Hor+ hooks inserted by anchor recipes (`recetas_ee.json`, verified by line hashes) |
| `captura` | scripted boot/combat routes capture the VU microprograms the game uploads |
| `vu1` | native VU1 programs (20 base + 5 Doble Filo routes); others, including A0FC (Unknown's final stage, not reached by the public routes), fall back to the exact interpreter |
| `vu0`, `g2b` | VU0 microprograms through the 14-stage G2b genealogy into `pipeline_g2b.inc` |
| build `B5` | engine without PGO |
| `train5` → `C5` | (`--pgo`) training run on recorded routes, then the final engine compiled with the fresh local profile |

The resulting engine and runtime DLLs are recorded in `<work>/active.json` (schema 3, profile `COMPLETO`).

## 3. Build the launcher
```
py -3 -I -B launcher\catalogo_local.py <folder with TekkenTagNativeRecompEngine.exe and the 6 DLLs>
powershell -NoProfile -ExecutionPolicy Bypass -File launcher\src\build.ps1 -Output <outdir>
```
`catalogo_local.py` writes the SHA-256 values of **your** engine into `engines.json`; the launcher refuses any engine that does not match.
Rename the built engine to `TekkenTagNativeRecompEngine.exe` and place it under `bin\`, with SDL2.dll, wgpu_native.dll and the four VC++
runtime DLLs, next to `TekkenTagNativeRecomp.exe` and `locales\`.

## 4. Tests
- Launcher: `TekkenTagNativeRecomp.exe --self-test | --launcher-tests | --render-tests | --engine-tests --data-root <dir> --workspace <package>`
  (set `TTNR_TEST_ISO` to your ISO for the real-ISO checks).
- Engine: `pipeline.py verify`; deterministic runs with `--run <frames>`, scripted input with `--press frame:button:frames`, frame dumps with
  `--frames-dir`. Use identical settings, inputs and frame counts to compare two builds.

## 5. Troubleshooting
- *Exact Clang 23.1.4 revision required*: install the pinned LLVM; other versions are rejected on purpose.
- *Missing or incompatible dependency*: the deps folder must contain the exact official files listed above.
- *ISO not compatible*: only the NTSC-U v2.00 dump with the SHA-256 above is supported.
- Paths: use short ASCII paths for the work folder.

## Reproducing the released v0.1.0 binary exactly
The released engine was linked from internal historical objects and a historical PGO profile. A public build is **functionally equivalent
but not byte-identical**. See [PROVENANCE.md](PROVENANCE.md) for the exact genealogy and its status.
