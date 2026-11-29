# Third-party notices

TekkenTagNativeRecomp would not exist without these projects. None of them is affiliated with or endorses this project.

## Code in this repository
| Component | Where | Revision | License | Text |
|---|---|---|---|---|
| ps2-web-recomp, © 2026 Samir Nuri: runtime base, `eerecomp`/`vurecomp` generators | `engine/herramientas/genesis/upstream_e026b97` (snapshot), `raiz_a6189b9` (project root), runtime files marked MIT in their SPDX headers | e026b97 / a6189b9 | MIT | `LICENSES/MIT-ps2-web-recomp.txt` |
| PCSX2 microVU, © PCSX2 Dev Team: exact VU multiply kernel (donor) | `engine/herramientas/genealogia/infra/simd_mul_donor.inc` and the VU0 code generated from it | 1ccd6a8dc3574771c138849039d71951a3a1c175 | GPL-3.0-or-later | `LICENSES/GPL-3.0-or-later.txt` |
| Play!, © Jean-Philip Desjardins: VLC tables for the IPU decoder | `engine/fuentes/motor/runtime/src/ipu/tables.hpp` (+ `NOTICE`) | as noted in the file | BSD-2-Clause | `LICENSES/BSD-2-Clause-Play.txt` |
| WebGPU native headers | build dependency, shipped with wgpu-native | wgpu-native 29.0.1.1 | BSD-3-Clause | `LICENSES/BSD-3-Clause-WebGPU.txt` |

Project-owned code (runtime/host changes, VU0 G2b genealogy, VU1 composition, EE recipes E2/Hor+, GPU/GS optimizations, F74, Crisol,
pipeline, launcher) is GPL-3.0-or-later. Each file's SPDX header or `.license` sidecar is authoritative. Code generated from the game is
not covered by any of these licenses.

## Components distributed only in the prebuilt package (not stored in this repository)
| Component | Version | License | Notes |
|---|---|---|---|
| SDL2.dll | 2.30.0 (official VC build) | zlib, © Sam Lantinga | `LICENSES/Zlib-SDL.txt` |
| wgpu_native.dll | v29.0.1.1 (official release) | MIT OR Apache-2.0, © gfx-rs developers | `LICENSES/MIT-wgpu-native.txt`, `LICENSES/Apache-2.0-wgpu-native.txt`. The DLL is built from 140 Rust packages listed in its Cargo.lock; their declared licenses are inventoried in [docs/WGPU_NATIVE_RUST_CRATES.md](docs/WGPU_NATIVE_RUST_CRATES.md). The individual copyright notices of each crate are not yet reproduced (pending: e.g. `cargo about` on that Cargo.lock) |
| msvcp140.dll, msvcp140_atomic_wait.dll, vcruntime140.dll, vcruntime140_1.dll | VC++ 14.44.35112 (Microsoft.VC143.CRT, unmodified, Microsoft-signed) | Microsoft Visual Studio 2022 "Distributable Code" terms | Distribution is limited to licensed Visual Studio users, files must be unmodified and shipped with the program (https://learn.microsoft.com/visualstudio/releases/2022/redistribution). The distributor's Visual Studio license must be confirmed by the owner |

## Tools (not redistributed)
LLVM/Clang 23.1.4 (Apache-2.0 WITH LLVM-exception), Visual Studio 2022 Build Tools and Windows SDK (Microsoft terms), CMake, Ninja, Python
(their own licenses), .NET Framework (Windows component).

Trademarks: "Tekken" and "Tekken Tag Tournament" belong to their owners; "PlayStation" belongs to Sony Interactive Entertainment. They are
used only to identify the compatible game.
