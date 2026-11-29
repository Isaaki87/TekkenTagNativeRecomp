# Building the launcher / Compilar el launcher — TekkenTagNativeRecomp v0.1.0

Requisitos / Requirements: Windows 10/11 x64, .NET Framework 4.8. No hace falta Visual Studio: se usa el compilador
`csc.exe` de `%WINDIR%\Microsoft.NET\Framework64\v4.0.30319` (C# 5).

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\launcher\build.ps1 -Output .\salida
```

Salida / Output: `TekkenTagNativeRecomp.exe` + `TekkenTagNativeRecomp.exe.config` + `build.log` (transcripción con SHA-256).

Fuentes / Sources (`launcher\`):
- `Core.cs`: catálogo, ISO, ELF, tarjeta, motor y lanzamiento;
- `UI.cs`: interfaz WPF y punto de entrada;
- `Tests.cs` y `LauncherTests.cs`: pruebas `--self-test`, `--engine-tests`, `--launcher-tests`, `--render-tests` y `--ui-play-smoke`;
- `engines.json`: SHA-256 del motor y de las DLL (recurso incrustado);
- `TT.ico`, `app.manifest`, `Launcher.exe.config` y `build.ps1`.

Localización / Localization: `locales\{en,es,languages}.json` (se distribuyen junto al exe).

Para las pruebas con la ISO real, define `TTNR_TEST_ISO` con la ruta de la ISO compatible.

El motor (`bin\TekkenTagNativeRecompEngine.exe`) **no** se compila aquí. Es el binario validado, con SHA-256
`b7498b77bcf103af8944583fc9f44cb708c464609ca4ce279d41c5b33b9247e4`. Su código fuente y su reproducibilidad
corresponden a OPERACIÓN CÓDIGO ABIERTO.
