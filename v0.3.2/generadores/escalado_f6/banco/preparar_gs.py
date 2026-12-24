"""GS VIII — copia de laboratorio de gs.cpp v0.1.0 (fuente publica, solo lectura) para el reproductor ex2.
Unico cambio: los registros internos CBP0/CBP1 de la carga condicional de CLUT (CLD 2..5), que en v0.1.0 son estaticos locales de
load_clut() y por eso NO forman parte de gs::State ni de la captura, pasan a ser variables globales ex2_cbp0/ex2_cbp1 (valor inicial ~0u,
identico) para que el reproductor pueda fijar su valor inicial, y se anade un gancho opcional de registro (nulo por defecto).
Con el gancho nulo y ~0u la semantica es la de v0.1.0. Salida: build/gs_exo.cpp, evidencia/parche_gs_exo.diff, evidencia/preparacion_gs.json"""
import hashlib, json, pathlib, difflib
LAB = pathlib.Path(__file__).resolve().parent.parent
SRC = LAB.parent / 'publicacion/operacion_github/repositorio_preparado/TekkenTagNativeRecomp/engine/fuentes/motor/runtime/src/gs/gs.cpp'
OLD = '    static std::uint32_t cbp0 = ~0u, cbp1 = ~0u;\n'
NEW = ('    std::uint32_t &cbp0 = ::ex2_cbp0, &cbp1 = ::ex2_cbp1;\n'
       '    if (::ex2_cld_log) ::ex2_cld_log(cld, static_cast<std::uint32_t>(tex0 >> 37) & 0x3FFFu, cbp0, cbp1);\n')
HEAD = ('#include <cstdint>\n'
        'std::uint32_t ex2_cbp0 = ~0u, ex2_cbp1 = ~0u;   // GS VIII: antes estaticos locales de load_clut()\n'
        'void (*ex2_cld_log)(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) = nullptr;\n')
src = SRC.read_text(encoding='utf-8')
assert src.count(OLD) == 1, 'patron de load_clut no encontrado una sola vez'
out = HEAD + src.replace(OLD, NEW)
B = LAB / 'build'; B.mkdir(exist_ok=True); (B / 'gs_exo.cpp').write_text(out, encoding='utf-8', newline='\n')
diff = ''.join(difflib.unified_diff(src.splitlines(True), out.splitlines(True), 'gs.cpp (v0.1.0)', 'gs_exo.cpp'))
(LAB / 'evidencia/parche_gs_exo.diff').write_text(diff, encoding='utf-8')
h = lambda b: hashlib.sha256(b).hexdigest()
info = {'fuente': str(SRC), 'fuente_sha256': h(SRC.read_bytes()), 'salida_sha256': h(out.encode()), 'lineas_cambiadas': diff.count('\n+') }
(LAB / 'evidencia/preparacion_gs.json').write_text(json.dumps(info, indent=1), encoding='utf-8'); print(json.dumps(info))
