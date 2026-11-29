"""GENESIS H3: recetas de transformacion EE (E2 fast-forward, Hor+) sobre fuentes recien generadas por eerecomp.
Una receta = (archivo, ancla estructural, ordinal de linea, SHA-256 de la linea de anclaje, lineas a insertar).  El ancla es una etiqueta de
direccion guest (L_XXXXXXXX), la firma de la funcion de unidad o la linea '#include "units.hpp"'; el SHA-256 verifica la linea sin publicarla.
Las lineas insertadas son codigo del proyecto (ganchos E2/Hor+); la receta NO contiene codigo traducido del juego.  E2 usa ademas la cabecera
variante herramientas/recetas/e2_ff_398cf8.hpp (verificacion SHA-256, sin palabras guest).  UMAC y E-DIV no son recetas: son cabeceras del
runtime (overlay de compilacion) y no modifican las unidades.
Modos:
  aplicar <generado> <salida> [recetas]  copia el generado, aplica las recetas verificando anclas y anade la cabecera E2; falla si un ancla no coincide
Registro: <salida>/recetas_ee.log"""
import sys, json, hashlib, pathlib, re, difflib, shutil
H = pathlib.Path(__file__).resolve().parent
lines = lambda p: p.read_bytes().replace(b'\r\n', b'\n').decode().split('\n')
sha = lambda s: hashlib.sha256(s.encode()).hexdigest()
ANCHOR = re.compile(r'^(L_[0-9A-F]{8}):$|^(void unit_[0-9A-F]{4}\(Cpu &c, std::uint32_t entry, std::uint32_t depth\) \{)$|^(#include "units\.hpp")$')
def anchor_of(a, i):
    k = i
    while k >= 0:
        m = ANCHOR.match(a[k])
        if m: return next(g for g in m.groups() if g), i - k
        k -= 1
    raise SystemExit(f'sin ancla para la linea {i}')
def aplicar(gen, out_final, rec, catalogo=None):
    # GENESIS-II (H4, pruebas negativas): (1) validacion del CONJUNTO de entrada frente al catalogo (si se indica): la receta solo es valida sobre
    # la salida EE completa y exacta (con semilla); (2) salida ATOMICA: se trabaja en <salida>.tmp y solo se renombra si todo verifica.
    doc = json.loads(rec.read_text(encoding='utf-8')); log = []
    if catalogo:
        ref = json.loads(pathlib.Path(catalogo).read_text(encoding='utf-8'))['ee_sha256']; got = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in gen.iterdir()}
        bad = sorted(k for k in set(ref) | set(got) if ref.get(k) != got.get(k))
        if bad: raise SystemExit(f'entrada EE incompatible con la receta: {len(bad)} archivos distintos del catalogo (p. ej. {bad[:3]})')
    if out_final.exists(): raise SystemExit(f'la salida ya existe: {out_final}')
    out = out_final.with_name(out_final.name + '.tmp')
    if out.exists(): shutil.rmtree(out)
    out.mkdir(parents=True)
    for p in sorted(gen.iterdir()): shutil.copyfile(p, out / p.name)
    by = {}
    for op in doc['operaciones']: by.setdefault(op['archivo'], []).append(op)
    for name, ops in by.items():
        a = lines(out / name); ins = []
        for op in ops:
            idx = []
            for k, l in enumerate(a):
                m = ANCHOR.match(l)
                if not m: continue
                g = next(x for x in m.groups() if x)
                if (op['ancla'] == 'firma_unidad' and g.startswith('void unit_')) or g == op['ancla']: idx.append(k)
            assert len(idx) == 1, (name, op['ancla'], len(idx))
            at = idx[0] + op['ordinal']
            if sha(a[at]) != op['sha256_linea_ancla']: shutil.rmtree(out); raise SystemExit(f'ancla no coincide: {name} {op["ancla"]}+{op["ordinal"]} (entrada incompatible)')
            ins.append((at, op['insertar'])); log.append(f'{name}: {op["ancla"]}+{op["ordinal"]} verificada, {len(op["insertar"])} lineas')
        for at, block in sorted(ins, reverse=True): a[at + 1:at + 1] = block
        (out / name).write_bytes('\n'.join(a).encode())
    for name, c in doc['cabeceras'].items():
        src = H / pathlib.Path(c['origen']).relative_to('herramientas')  # GENESIS-II: relativo a la herramienta
        assert hashlib.sha256(src.read_bytes()).hexdigest() == c['sha256'], name
        shutil.copyfile(src, out / name); log.append(f'cabecera {name} {c["sha256"][:16]}')
    (out / 'recetas_ee.log').write_text('\n'.join(log) + '\n', encoding='utf-8'); out.rename(out_final); print('\n'.join(log))
if __name__ == '__main__':
    args = [x for x in sys.argv[1:] if not x.startswith('--catalogo=')]; cat = next((x.split('=', 1)[1] for x in sys.argv[1:] if x.startswith('--catalogo=')), None)
    mode, gen = args[0], pathlib.Path(args[1])
    if mode != 'aplicar': raise SystemExit('modo no soportado: ' + mode)
    aplicar(gen, pathlib.Path(args[2]), pathlib.Path(args[3]) if len(args) > 3 else H / 'recetas/recetas_ee.json', cat)
