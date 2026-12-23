# Provenance / Procedencia — TekkenTagNativeRecomp v0.3.0

## Engines / Motores

The package contains **no finished engine**. `builder/engine/avx2.part` and `sse41.part` are the engines tested for v0.3.0 with every area
derived from the game, and the PCSX2-derived helper compiled together with it, filled with zeros. The launcher completes the one your
processor needs from your own ISO.

El paquete **no contiene ningún motor terminado**. `avx2.part` y `sse41.part` son los motores probados para la v0.3.0 con todas las zonas
derivadas del juego, y la función derivada de PCSX2 compilada con ellas, rellenas de ceros. El launcher completa con tu ISO el que necesita
tu procesador.

| Incomplete / Incompleto | SHA-256 | Zero-filled / A cero | Finished engine / Motor terminado (SHA-256) |
|---|---|---|---|
| `avx2.part` | `499ac009abfacc274ae908a101862b2f428a891d59a54a35cf20a493752fa501` | 6,509,607 bytes | `bin/TekkenTag.exe` `f6a8003be94265bce7289566e8705ea13b9d11ee8719d7f1fde87fe7a08651f9` |
| `sse41.part` | `8954406e4ff43d88d42025d036eb10a48f1be7dd912d6c33846e8c801bb86c23` | 6,441,133 bytes | `bin/TekkenTag-sse41.exe` `66877e0c459f6323792538b89e58a1730044e99fcb89c0d1bd299a11e520e093` |

What the incomplete engines contain: ps2-web-recomp runtime (MIT, Samir Nuri) with project changes; IronGS Core (Apache-2.0), derived from
CoreGS (João Alano and GT4Recomp contributors); the game adapter, IronMenu, IronCheats and SaveGuard (project code); Play! VLC tables
(BSD-2-Clause); WebGPU headers (BSD-3-Clause).

`builder/engine/*.json` lists only addresses, sizes and symbol numbers: where each locally compiled piece goes.

## How the engine is completed / Cómo se completa

`builder/genera.py` checks the ISO by SHA-256, takes the program from it, translates the main processor code and the two vector units'
programs, compiles the result with the bundled clang and puts it in place. The finished file is accepted only with the exact SHA-256 above.
Everything runs locally and offline, and its work folder is deleted at the end.

The finished engine contains game code, which belongs to its rights holders, and a GPL-3.0-or-later component. **It is for your own use: do
not redistribute it.** / **Es para tu uso propio: no lo redistribuyas.** This arrangement avoids distributing game code; it is not legal
advice or a guarantee for every country.

## Third-party files / Archivos de terceros

| File | Origin | SHA-256 |
|---|---|---|
| `bin/SDL2.dll` | SDL 2.30.0 | `df6be1cd49d741d1a3963eca3f32dea9aa78c39de6e876aabfe74bd2ae528872` |
| `bin/dxcompiler.dll` | DirectX Shader Compiler 1.9.0.5512 | `42482d501deaab38192234c5c97930686fd57f3dab1ea8b91bfd96d0ff66b12d` |
| `bin/wgpu_native.dll` | wgpu-native v29.0.1.1 | `5e26249c40dcdac43f5adca3195fcf40e4ec6c67472b38510165f411fcc198e7` |
| `builder/llvm/bin/clang.exe` | LLVM/clang 23.1.4 | `cfc98ffdc58255a57fbe916f2fe29d363f01a255b83908ee226feeb94a189a9a` |
| `builder/python/python.exe` | Python 3.10.5 | `0467df606d98305b25a040e051cf8876a553a61da1031e51e6e77b15fb18b964` |
| `builder/python/python310.dll` | Python 3.10.5 | `5783c5c5a3ffce181691f19d27de376a03010d32e41360b72bcdbd28467cfcc5` |
| `builder/bin/eerecomp.exe` | ps2-web-recomp, project build | `242087d49f634c14e89d3506ed43ee14af23c3865607c2d31869eab20b885cac` |
| `builder/bin/vurecomp.exe` | ps2-web-recomp, project build | `5f268c1d1d4b6d6b3efde6d8ebff0fe3e6ac76f68f65b7ac84e65d5523773de3` |
| `builder/bin/vurecomp_exact.exe` | ps2-web-recomp, project build | `20c38a9e8108df8cce9a2010feb499af923e31ef3a7bfa636ec6ba7c5cf631a6` |

`dxcompiler.dll` and `clang.exe` are new in v0.3.0. SDL2 and wgpu-native are identical to v0.2.2.

## Launcher and updater — `Launcher.exe`, `IronUpdater.exe`

- Project code (C#, .NET Framework 4.8 / WPF), GPL-3.0-or-later. Complete sources:
  `source/TekkenTagNativeRecomp-v0.3.0-launcher-source.zip`.
- Network: only the public release list of the official GitHub repository and, after the user accepts, its release files. If the Visual
  C++ Redistributable is missing, a button opens Microsoft's download address in your browser. No telemetry.

## Sources / Fuentes — `TekkenTagNativeRecomp-v0.3.0-source.zip`

Project sources of the engine, launcher, updater, generator (`builder/`, `builder_tools/`) and packaging. **Not included:** code generated
from the game and IronGS Core sources (Apache-2.0, private repository). Without IronGS Core the incomplete engines cannot be compiled
again from this archive. / Sin IronGS Core no se pueden volver a compilar los motores incompletos con este archivo.

## Not included / No incluido

ISO, BIOS, the original program, translated game code, music, video, textures, models, memory cards, saves and personal data. The launcher
creates an empty memory card locally.

Earlier releases (v0.1.0 to v0.2.2) do include engines with translated game code; the questions stated in their own notes remain open for
them. / Las versiones anteriores sí incluyen motores con código del juego traducido; sus cuestiones abiertas siguen igual.
