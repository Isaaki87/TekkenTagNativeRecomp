# TekkenTagNativeRecomp v0.3.1 — project sources / fuentes propias

| Folder | Contents |
|---|---|
| `fuentes/`, `generadores/` | Sources and generators published with v0.2.2, unchanged. They are still the base of the engine |
| `v030/motor/`, `v030/cambios/`, `v030/construccion/` | Engine sources as the v0.3.0 build uses them, the files that replace or extend them, and the build recipe |
| `v031/cambios/`, `v031/construccion/` | The files that change in v0.3.1 (presentation queue, window, IronGS adapter, session log) and their build script. They replace `gs_f4.cpp`, `window_f5.cpp` and `irongs_gs_f5.cpp` |
| `launcher_v031/` | Complete sources of the launcher and IronUpdater |
| `builder/` | Generator that completes the engine on the user's PC from the user's ISO |
| `builder_tools/` | Sources of its translators: `upstream_e026b97` (`eerecomp`, `vurecomp`) and `raiz_a6189b9` (`vurecomp_exact`). clang, `-std=c++20 -O3 -DNDEBUG -fms-runtime-lib=static` |
| `packaging/` | Scripts that empty the engines and assemble the package |

Finished engines / Motores terminados: `TekkenTag.exe` `4f916e0f81f53e9e6d801d434eb7f4ad852b6e30b9e29089fbf54692ca34dd36`, `TekkenTag-sse41.exe` `425bf69314e91714248d1c07463769520f0da0f30213495b76c0f7cd51dbe859`.

**Not included:** code generated from the game (the builder makes it from your ISO), the ISO/ELF, IronGS Core (Apache-2.0, private repository),
compilers and SDKs. Without IronGS Core this archive cannot recompile the incomplete engines. `v030/NO_INCLUIDO.json` lists what is
missing by SHA-256.

**No incluido:** código generado a partir del juego (lo crea el generador con tu ISO), ISO/ELF, IronGS Core (Apache-2.0, repositorio privado),
compiladores y SDK. Sin IronGS Core no se pueden volver a compilar los motores incompletos con este archivo.

Licences: ps2-web-recomp MIT; PCSX2-derived helper, launcher, IronUpdater and project code GPL-3.0-or-later; the rest as noted in each file
and in `LICENSES/`. Personal paths of the build machine are replaced with `%USERPROFILE%`.
