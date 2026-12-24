# v0.3.2 — source changes / cambios en las fuentes

**English.** Two changes over v0.3.1, both compiled into the AVX2 and SSE4.1 engines:

1. **Texture uploads (IronGS Core, private repository, not included).** Two alignment conditions are wider. The host-to-local copy by page
   runs, and the check that an upload writes whole blocks (used to recognise repeated uploads), now also accept transfers whose base does not
   start on a page boundary. Depth formats, and transfers that wrap around memory or the 2048 coordinate range, keep the previous path.
2. **2D interface in 16:9.** Lines inserted in units `001E`, `0026` and `0027`: the X coordinates of tiles and frames are compressed to 3/4
   around the centre, like the rest of the interface. Layers that reach the screen edges are not changed. See `builder/ee/recetas.json`.

`construccion/compilar_tigre.py` is the script that built the engines; it needs files that are not included.

**Español.** Dos cambios sobre la v0.3.1, en los motores AVX2 y SSE4.1:

1. **Subidas de texturas (IronGS Core, repositorio privado, no incluido).** Se amplían dos condiciones de alineación. La copia por tramos
   de página y la comprobación de que una subida escribe bloques enteros (con la que se reconocen las repetidas) admiten también envíos que
   no empiezan en límite de página. Los formatos de profundidad y los envíos que dan la vuelta a la memoria o a las coordenadas siguen igual.
2. **Interfaz 2D en 16:9.** Líneas insertadas en las unidades `001E`, `0026` y `0027`: la X de casillas y recuadros se comprime a 3/4
   desde el centro, como el resto de la interfaz. Las capas que llegan al borde de la pantalla no cambian. Ver `builder/ee/recetas.json`.

`construccion/compilar_tigre.py` es el script que construyó los motores; necesita archivos que no se incluyen.
