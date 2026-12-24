# Procedencia y condiciones de la entrega experimental

Base: ps2-web-recomp, copyright (c) 2026 Samir Nuri, licencia MIT conservada en `LICENSE-runtime-MIT`. Este árbol contiene infraestructura genérica de generación. La construcción NÚCLEO regenera EE y VU desde la ISO local; no reutiliza objetos ni fuentes guest históricos. Los recuentos del experimento antiguo no certifican la salida de una construcción nueva.

`src/simd_mul_donor.inc` conserva el componente de fase19 bajo GPL-3.0-or-later y su referencia al checkout PCSX2 `1ccd6a8dc3574771c138849039d71951a3a1c175`. Se conserva aquí la licencia completa en `COPYING.GPLv3`. El fichero generado incorpora ese componente con atributos de destino AVX2.

Los kernels de suma/resta y publicación MAC/STATUS de fase20 son código nuevo. Los avisos MIT de esos ficheros se conservan; la combinación experimental que incluye el componente GPL se ofrece bajo GPL-3.0-or-later. No se ha importado el motor microVU completo.

Se consultaron localmente `microVU_Upper.inl`, `microVU_Execute.inl` y el trabajo previo sobre microVU. Se consultaron `native/fp4.hpp` y `tools/vu_recomp/src/vurecomp.cpp` de GT4 staticrecomp, copyright (c) 2026 João Alano and GT4Recomp contributors, MIT. La política de elegir escalares para VF0 y máscaras pequeñas se adoptó tras esa inspección; no se copió su kernel de suma.

Los binarios enlazan las dependencias SDL2 y wgpu-native ya instaladas y contienen objetos traducidos del juego del usuario. Son artefactos locales de prueba, no una distribución pública preparada. No se incluye la ISO, BIOS, claves ni una descarga del juego. No se ha publicado ni subido el proyecto.
