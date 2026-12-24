# TekkenTagNativeRecomp v0.3.2 — project sources / fuentes propias

| Folder | Contents |
|---|---|
| `fuentes/`, `generadores/` | Sources and generators published with v0.2.2, unchanged. They are still the base of the engine |
| `v030/motor/`, `v030/cambios/`, `v030/construccion/` | Engine sources as the v0.3.0 build uses them, the files that replace or extend them, and the build recipe |
| `v031/cambios/`, `v031/construccion/` | The files that change in v0.3.1 (presentation queue, window, IronGS adapter, session log) and their build script. They replace `gs_f4.cpp`, `window_f5.cpp` and `irongs_gs_f5.cpp` |
| `v032/` | What changes in v0.3.2 and the script that builds its engines. The 16:9 menu fix is complete in `builder/ee/recetas.json`; the texture upload fix belongs to IronGS Core and is only described |
| `launcher_v032/` | Complete sources of the launcher and IronUpdater |
| `builder/` | Generator that completes the engine on the user's PC from the user's ISO |
| `builder_tools/` | Sources of its translators: `upstream_e026b97` (`eerecomp`, `vurecomp`) and `raiz_a6189b9` (`vurecomp_exact`). clang, `-std=c++20 -O3 -DNDEBUG -fms-runtime-lib=static` |
| `packaging/` | Scripts that empty the engines and assemble the package |

Finished engines / Motores terminados: `TekkenTag.exe` `435d2be82a0dd50044ff3a07dba99b073089add30affd3fccba3579448cf9833`, `TekkenTag-sse41.exe` `dd60af28fe23656a105002e1e262dde3309dce8ab8655b8c01ebe1bfbd6fae0a`.

**Not included:** code generated from the game (the builder makes it from your ISO), the ISO/ELF, IronGS Core (Apache-2.0, private repository),
compilers and SDKs. Without IronGS Core this archive cannot recompile the incomplete engines. `v030/NO_INCLUIDO.json` lists what is
missing by SHA-256.

**No incluido:** código generado a partir del juego (lo crea el generador con tu ISO), ISO/ELF, IronGS Core (Apache-2.0, repositorio privado),
compiladores y SDK. Sin IronGS Core no se pueden volver a compilar los motores incompletos con este archivo.

Licences: ps2-web-recomp MIT; PCSX2-derived helper, launcher, IronUpdater and project code GPL-3.0-or-later; the rest as noted in each file
and in `LICENSES/`. Personal paths of the build machine are replaced with `%USERPROFILE%`.
