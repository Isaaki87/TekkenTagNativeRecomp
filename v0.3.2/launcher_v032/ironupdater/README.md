# IronUpdater

Actualizador para ports publicados en GitHub Releases. Independiente del motor y del juego. Licencia MIT.

## Usarlo en otro port

1. Copia esta carpeta y edita `product.json`: identificador, repositorio, nombre del ZIP, launcher, carpetas protegidas y archivos obligatorios.
   Se incrusta al compilar, así que el repositorio oficial no se puede cambiar editando un archivo de la instalación.
2. Compila con `construir.ps1`. Con `-Prueba` genera además las pruebas y un ejecutable que admite un servidor local; ese no se distribuye.
3. En el launcher (.NET Framework 4.8), incluye `Core.cs` y `Texts.cs`. `launcher/launcher/Updating.cs` es un ejemplo completo:
   consultar, abrir IronUpdater, deshacer una instalación a medias y limpiar.
4. El launcher debe responder a la orden de `HealthCheck` con código 0 si reconoce sus archivos, sin ventana y sin escribir nada.

## Cómo debe ser una publicación

- Etiqueta `vX.Y.Z`, sin marcar como borrador ni como versión preliminar.
- El ZIP con el nombre exacto de `Asset` y, al lado, `<zip>.sha256` o `SHA256SUMS.txt` con la línea `huella  nombre.zip`.
- Dentro del ZIP, en la raíz o en una sola carpeta: `version.json` (`{"Id":"…","Version":"X.Y.Z"}`), `SHA256SUMS.txt` con **todos** los
  demás archivos, el launcher, `IronUpdater.exe` y los archivos de `Required`.
- Nada en las carpetas protegidas ni con extensiones prohibidas.
- Las novedades pueden llevar los apartados `### English` y `### Español`; se muestra el del idioma del usuario.

Para comprobar un ZIP antes de publicarlo: `Pruebas.exe --paquete <zip> <instalación de prueba> X.Y.Z`.

## Cómo instala

Trabaja en `<instalación>\.ironupdater`. Descarga, comprueba la huella, extrae y valida sin tocar nada. Después anota un diario, cambia
los archivos de uno en uno guardando los anteriores, comprueba el resultado, arranca una vez el launcher nuevo y solo entonces da la
versión por buena. Si algo falla antes, vuelve lo anterior. Si se corta, lo deshace el launcher la próxima vez que se abra.
