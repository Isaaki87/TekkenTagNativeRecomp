<p align="center"><img src="assets/banner.png" alt="Tekken Tag Native Recomp" width="100%"></p>

# Tekken Tag Native Recomp

> **Versión actual: [v0.3.0](https://github.com/Isaaki87/TekkenTagNativeRecomp/releases/tag/v0.3.0).** Es completa y jugable con tu propia ISO: el launcher construye el motor en tu ordenador y la
> descarga no contiene código del juego. Sus fuentes están en [`v0.3.0/`](v0.3.0/README.md). El resto de esta página describe la v0.1.0.

**Recompilación estática nativa de Tekken Tag Tournament (PS2), centrada en la fidelidad, el rendimiento y la portabilidad.**

*Read this document in English: [README.md](README.md)*

TekkenTagNativeRecomp (TTNR) traduce por adelantado a C++ el código de PlayStation 2 del juego y lo compila como programa nativo para
Windows x64: la CPU principal (EE) y los microprogramas de las unidades vectoriales (VU0/VU1). Un runtime propio emula el hardware que el
juego necesita, y la imagen se dibuja con WebGPU (Vulkan, o Direct3D 12 como opción experimental).

## Características
- Recompilación estática nativa para Windows x64 (EE, VU0 y VU1 traducidos por adelantado).
- Objetivo de 60 FPS originales, conservando el límite y la cadencia propios del juego.
- Renderizador Vulkan (recomendado); Direct3D 12 experimental.
- Resolución interna x1, x2 y x3; relación de aspecto 4:3 original; 16:9 (Hor+) experimental.
- Teclado y mandos (SDL GameController; dos jugadores).
- Partidas gestionadas por el propio juego en una tarjeta de memoria emulada.
- Launcher bilingüe (español/inglés) que verifica tu imagen de disco.
- Optimizaciones EE, VU0, VU1 y GS/GPU (consulta [OPTIMIZATIONS.md](OPTIMIZATIONS.md)).
- Compilación desde fuentes: todo lo derivado del juego se genera localmente a partir de una ISO compatible, con optimización guiada por perfil (PGO) local.

## Estado
**v0.1.0, primera versión pública.** Jugable en Windows x64. Las comprobaciones de fidelidad comparan el estado completo de la máquina
emulada, los ciclos y las imágenes en los escenarios probados. Consulta *Limitaciones conocidas* más abajo.

## Requisitos del sistema

| | |
|---|---|
| **Obligatorios** | Windows 10 u 11 de 64 bits; CPU x86-64 con **AVX2 y FMA3**; GPU y controlador con **Vulkan** (o Direct3D 12 para el backend experimental); .NET Framework 4.8 (incluido en Windows 10 1903+ y Windows 11) |
| **Probado** | PC de desarrollo: AMD Ryzen 7 5700X3D, Windows, Vulkan. En los escenarios medidos mantuvo una mediana de 16,67 ms por cuadro (60 FPS) limitado tanto a 4 como a 8 núcleos físicos |
| **Recomendado** | Controlador Vulkan reciente; empieza con resolución interna x1 |
| **Aún no validado** | Otras CPU/GPU (AMD, Intel y NVIDIA son objetivos previstos) y portátiles como el ROG Ally X (solo pruebas del propietario, sin cifras certificadas) |
| **Futuro (no disponible)** | Linux, Steam Deck, ARM64 y otras plataformas; consulta [ROADMAP.md](ROADMAP.md) |

No se garantizan 60 FPS en cualquier equipo.

## Versión compatible del juego

| Campo | Valor |
|---|---|
| Juego | Tekken Tag Tournament, PlayStation 2 |
| Región / serial / revisión | NTSC-U (USA) · SLUS-20001 · 2.00 |
| Imagen | ISO, exactamente 634.030.080 bytes |
| SHA-256 | `b6b7286de3f23f67659f25c42a681a0681ee988b35bbd139356f8ac0d9398956` |

Debes poseer el juego y crear la ISO desde tu propio disco original. Las versiones PAL y NTSC-J no son compatibles. Este proyecto no
incluye ni proporciona la ISO, la BIOS ni recursos del juego.

## Instalación (paquete precompilado)
1. Descarga `TekkenTagNativeRecomp-v0.1.0-win64.zip` desde Releases y comprueba su SHA-256 con `SHA256SUMS.txt`.
2. Extrae el ZIP completo en una carpeta nueva con ruta corta (por ejemplo `C:\TTNR`).
3. Ejecuta `TekkenTagNativeRecomp.exe`. Windows SmartScreen puede avisar porque los archivos no están firmados.
4. Pulsa **SELECCIONAR ISO** y elige tu ISO compatible. Se verifica, nunca se copia, y se recuerda su ubicación.
5. Opcional: abre **OPCIONES** (Pantalla / Controles).
6. Pulsa **JUGAR**.

Para jugar no necesitas Visual Studio, LLVM, CMake, Ninja, Python ni entrenamiento PGO.

**Dónde se guardan tus datos:** todo está en `datos\`, junto al launcher:
- `settings-v1.json`: opciones;
- `Saves\Card1.ps2`: tarjeta de memoria;
- `Installation\`: datos verificados extraídos de tu ISO;
- `Logs\` y `GameLogs\`: registros locales.

No se envía nada por la red; no hay telemetría ni actualizador.

**Actualizar a una versión futura:** extrae la nueva versión en una carpeta nueva y copia la carpeta `datos\Saves` (y, si quieres,
`settings-v1.json`) desde la carpeta antigua. Conserva la carpeta antigua hasta comprobar que tus partidas cargan.

## Controles
- **Jugador 1:** teclado y primer mando. **Jugador 2:** segundo mando.
- **Mando → PS2:**
  - A/B/X/Y = Cruz/Círculo/Cuadrado/Triángulo;
  - LB/RB = L1/R1; LT/RT = L2/R2 (analógicos); pulsar sticks = L3/R3;
  - Vista/Back = SELECT; Menú/Start = START;
  - cruceta y stick izquierdo = direcciones.
- **Teclado (J1):**
  - flechas = direcciones;
  - Z = Cruz, X = Círculo, A = Cuadrado, S = Triángulo;
  - Q/W = L1/R1; 1/2 = L2/R2;
  - Intro = START; Retroceso = SELECT.
- **F11** alterna la pantalla completa.
- La asignación de botones se cambia en el juego (OPTIONS → CONTROLLER SETUP). La vibración que pide el juego se envía a los mandos compatibles.

## Opciones gráficas
- **API gráfica:** Vulkan (predeterminada, recomendada) o Direct3D 12 (**experimental**, con diferencias visuales conocidas).
- **Resolución interna:** x1 (640×448, predeterminada), x2 y x3. Las escalas altas aumentan mucho la carga de la GPU.
- **Relación de aspecto:** 4:3 (predeterminada) o **16:9 Hor+ (experimental)**. Amplía el combate 3D, pero **los vídeos de introducción (FMV) se ven estirados**.
- **Salida:** pantalla completa sin bordes a la resolución del escritorio, o ventana (de 960×720 a 2560×1440).
- **Velocidad de cuadros:** límite original de 60 FPS; sin desbloqueo, escaladores ni generación de fotogramas.

## Limitaciones conocidas
- Solo Windows x64; AVX2 y FMA3 obligatorios.
- Direct3D 12 y 16:9 son experimentales; los FMV se estiran en 16:9.
- No se han certificado los finales, el modo Theater ni los controles de consolas portátiles.
- Los ejecutables no están firmados. La ruta de la carpeta de datos debería ser ASCII.
- El README del paquete v0.1.0 dice que el escenario de Unknown usa una ruta VU1 interpretada. Es una errata: el motor publicado ejecuta
  ese programa (A0FC) en código nativo. Los motores compilados desde fuentes lo ejecutan con el intérprete exacto (consulta [PROVENANCE.md](PROVENANCE.md)).

## Compilación desde fuentes
Consulta [BUILDING.md](BUILDING.md). Con las herramientas en las versiones fijadas (Clang 23.1.4, VS 2022 Build Tools, SDL 2.30.0,
wgpu-native 29.0.1.1), un único comando regenera desde tu ISO todos los componentes derivados del juego y compila el motor con un perfil
PGO local (unos 9 minutos en el PC de desarrollo). Una compilación desde fuentes es funcionalmente equivalente al motor publicado en los
escenarios probados, pero **no es idéntica byte a byte**:
- el motor publicado tiene 20+6 programas VU1 nativos; una compilación desde fuentes tiene 20+5 (A0FC se interpreta; el impacto no se ha medido);
- una compilación desde fuentes usa su propio perfil PGO.

Detalles: [PROVENANCE.md](PROVENANCE.md), [ARCHITECTURE.md](ARCHITECTURE.md), [OPTIMIZATIONS.md](OPTIMIZATIONS.md).

## Contribuir
Lee [CONTRIBUTING.md](CONTRIBUTING.md). Los cambios deben preservar la fidelidad de la simulación, el límite de 60 FPS, la estabilidad
y la eficiencia, mantener la portabilidad, respetar las licencias y ser reproducibles. Nunca subas datos del juego, código generado,
perfiles, estados guardados ni tarjetas de memoria. Informa de problemas de seguridad en privado ([SECURITY.md](SECURITY.md)).

## Créditos
- **[PCSX2](https://github.com/PCSX2/pcsx2)** y sus colaboradores: el núcleo exacto de multiplicación VU usado en la ruta VU0 deriva de
  PCSX2 microVU (commit 1ccd6a8, GPL-3.0-or-later). PCSX2 no respalda este proyecto.
- **ps2-web-recomp** (© 2026 Samir Nuri, MIT): base del runtime y generadores `eerecomp`/`vurecomp`, que este proyecto amplía.
- **[Play!](https://github.com/jpd002/Play-)** (© Jean-Philip Desjardins y colaboradores, BSD-2-Clause): tablas VLC del decodificador IPU (vídeo).
- **[SDL](https://www.libsdl.org/)** (zlib): ventana, entrada y audio.
- **[wgpu-native](https://github.com/gfx-rs/wgpu-native) / gfx-rs** (MIT OR Apache-2.0) y **cabeceras WebGPU native** (BSD-3-Clause): renderizado.
- LLVM/Clang, runtime de Microsoft Visual C++ y .NET Framework: herramientas y runtime del sistema.
- Proyecto, optimizaciones y launcher: Isaaki87 y los colaboradores de TekkenTagNativeRecomp.

Avisos completos: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Fuentes del componente VU0 derivado de PCSX2
La ruta VU0 utiliza un helper de multiplicación exacta adaptado de PCSX2 microVU (revisión original
`1ccd6a8dc3574771c138849039d71951a3a1c175`, GPL-3.0-or-later), no el JIT microVU completo.
El helper, la envoltura de kernels rápidos con su ruta de recuperación exacta y los scripts de adaptación/generación ya estaban
publicados desde la v0.1.0, tanto en este repositorio como en el ZIP oficial de fuentes. Los enlaces al repositorio están fijados
a la revisión v0.1.0 auditada `08a5725340c7ad531af6fef32227b2332140a0f1`; el enlace al ZIP identifica el archivo oficial de esa versión.

- [simd_mul_donor.inc](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/infra/simd_mul_donor.inc).
- [fast_kernels.inc](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/infra/fast_kernels.inc).
- [p20_prepare.py](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/originales/p20_prepare.py).
- [genealogia_g2b.py](https://github.com/Isaaki87/TekkenTagNativeRecomp/blob/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia/genealogia_g2b.py).
- [Directorio completo de la genealogía](https://github.com/Isaaki87/TekkenTagNativeRecomp/tree/08a5725340c7ad531af6fef32227b2332140a0f1/engine/herramientas/genealogia).
- [ZIP oficial de fuentes v0.1.0](https://github.com/Isaaki87/TekkenTagNativeRecomp/releases/download/v0.1.0/TekkenTagNativeRecomp-v0.1.0-source.zip).

Estos enlaces permiten localizar el helper adaptado y sus fuentes de integración; **no** acreditan que el repositorio o el ZIP sean
la Fuente Correspondiente completa del motor precompilado. En particular, aquí no se publican las unidades generadas derivadas
del juego, y siguen vigentes las diferencias y cuestiones de licencia pendientes descritas en [PROVENANCE.md](PROVENANCE.md).
Esta aclaración no declara cumplimiento GPL completo del motor distribuido.

## Licencia
El proyecto en conjunto se distribuye bajo **GPL-3.0-or-later** ([LICENSE](LICENSE)). Los archivos de terceros conservan sus licencias
(MIT, BSD-2-Clause, BSD-3-Clause, zlib, GPL-3.0-or-later), indicadas en las cabeceras SPDX y en `LICENSES/`.
- El código generado a partir del juego no está cubierto por estas licencias y nunca se guarda en este repositorio.
- El motor precompilado contiene código del juego traducido del programa original. Sus cuestiones de licencia se describen en
  [PROVENANCE.md](PROVENANCE.md).
- El paquete de fuentes **no** es la Fuente Correspondiente completa del motor precompilado.

## Aviso de independencia
TekkenTagNativeRecomp es un proyecto independiente y no oficial. No está afiliado, patrocinado ni respaldado por Bandai Namco, Sony ni
PCSX2. «Tekken» y «Tekken Tag Tournament» son marcas de sus titulares; «PlayStation» es una marca de Sony Interactive Entertainment.
Exigir una copia original del juego no hace por sí sola lícita ninguna distribución, y la existencia de proyectos similares no constituye
una autorización jurídica.
