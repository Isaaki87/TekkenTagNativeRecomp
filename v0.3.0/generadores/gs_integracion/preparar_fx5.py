"""GS VIII — integracion: gpu.cpp de PRODUCCION con FX5 (laboratorio nuevo; F5 y v0.1.0 intactos, solo lectura).
Fuente: technical_preview_2_rc2/source/gpu.cpp (= v0.1.0 publico, SHA 4194bdf5...). Cambios (y solo estos):
  1) antes de snapshot_batch se inserta namespace fx5 { ... } con la regla FX5 copiada LITERALMENTE de gs_certificacion/build/exo_fx5.inc
     (que a su vez es copia literal de gs_fantasmas/banco/fx_hook.inc, GS VI; SHA de cada segmento verificado);
  2) el vaciado por feedback de draw(): '... ) emit_all();' -> '... ) && !fx5::bbox_free(setup, rect)) emit_all();'
     (exactamente la politica B certificada en V3-V5: exo::skip con policy 1 == !bbox_free).
Salidas: src/gpu_fx5.cpp (produccion), src/gpu_fx5_banco.cpp (= gpu_fx5.cpp + API exo_* minima para enlazar con ex2, sin cambiar la regla),
evidencia/parche_fx5.diff, evidencia/preparacion_fx5.json."""
import hashlib, json, pathlib, difflib
LAB = pathlib.Path(__file__).resolve().parent; O = LAB.parent
SRC = O / 'technical_preview_2_rc2/source/gpu.cpp'; SHA = '4194bdf54010496881022696b497086c3ed37eb7ac6a219120ea0736fb8c7a44'
INC = O / 'gs_certificacion/build/exo_fx5.inc'
SEG = json.loads((O / 'gs_certificacion/evidencia/preparacion_gpu.json').read_text(encoding='utf-8'))['segmentos_fx5_sha256']
raw = SRC.read_bytes(); assert hashlib.sha256(raw).hexdigest() == SHA, 'gpu.cpp RC2 inesperado'
crlf = b'\r\n' in raw
orig = raw.decode('utf-8').replace('\r\n', '\n')
inc = INC.read_text(encoding='utf-8')
body = inc.split('\n', 1)[1]   # sin la linea de cabecera generada
# verificacion de segmentos literales de GS VI
h = (O / 'gs_fantasmas/banco/fx_hook.inc').read_text(encoding='utf-8')
def seg(a, b): i = h.index(a); return h[i:h.index(b, i)]
segs = {'tablas_geo': seg('const unsigned char kB32', '// bloque fisico'), 'paginas': seg('inline void set_page', 'void mark('),
        'logical_pages': seg('template <class F> inline void logical_pages', 'inline void dblk_mark'), 'bbox_free': seg('u64 n_refine = 0;', 'struct WriteInfo')}
assert {k: hashlib.sha256(v.encode()).hexdigest() for k, v in segs.items()} == SEG, 'segmentos FX5 distintos de GS VI'
assert body == ''.join(segs.values()), 'exo_fx5.inc no es la concatenacion literal'
ns = ('// FX5 (GS VI, certificado en GS VIII V3-V5): un vaciado por feedback se omite si las paginas logicas que escribe el lote abierto\n'
      '// (FB y Z si escribe Z, sobre su caja minima) no se solapan con las del rectangulo de textura del nuevo draw.\n'
      'namespace fx5 {\nusing u32 = std::uint32_t;\nusing u64 = std::uint64_t;\n' + body + '}  // namespace fx5\n')
R = [('std::uint32_t snapshot_batch(std::uint32_t prims, std::uint32_t &lo,', ns + 'std::uint32_t snapshot_batch(std::uint32_t prims, std::uint32_t &lo,'),
     ('                    if (frame || (b.zwrite && used.overlaps(b.z_range.lo, b.z_range.hi))) emit_all();',
      '                    if ((frame || (b.zwrite && used.overlaps(b.z_range.lo, b.z_range.hi))) && !fx5::bbox_free(setup, rect)) emit_all();')]
t = orig
for a, b in R:
    assert t.count(a) == 1, f'ancla: {a[:60]!r}'
    t = t.replace(a, b)
(LAB / 'src').mkdir(exist_ok=True); (LAB / 'evidencia').mkdir(exist_ok=True)
enc = lambda s: (s.replace('\n', '\r\n') if crlf else s).encode('utf-8')
(LAB / 'src/gpu_fx5.cpp').write_bytes(enc(t))
api = ('\n// ---- SOLO BANCO (gpu_fx5_banco.cpp): API exo_* minima para enlazar ex2 con la fuente de produccion; no toca la regla ----\n'
       'namespace ps2::gs::gpu {\nvoid exo_init(int, bool) { g_timestamps = false; }\nvoid exo_counters(std::uint64_t *o) { for (int i = 0; i < 38; ++i) o[i] = 0; }\n'
       'void exo_reset_counters() {}\nstd::uint64_t exo_ts_collect() { return 0; }\nvoid exo_wait_gpu() {}\nstd::uint32_t exo_scale() { return g_scale; }\n'
       'std::uint64_t exo_ts_lost() { return 0; }\n}  // namespace ps2::gs::gpu\n')
(LAB / 'src/gpu_fx5_banco.cpp').write_bytes(enc(t + api))
diff = ''.join(difflib.unified_diff(orig.splitlines(True), t.splitlines(True), 'gpu.cpp (v0.1.0 RC2)', 'src/gpu_fx5.cpp'))
(LAB / 'evidencia/parche_fx5.diff').write_text(diff, encoding='utf-8', newline='\n')
sh = lambda p: hashlib.sha256((LAB / p).read_bytes()).hexdigest()
meta = {'fuente': str(SRC), 'fuente_sha256': SHA, 'gpu_fx5_sha256': sh('src/gpu_fx5.cpp'), 'gpu_fx5_banco_sha256': sh('src/gpu_fx5_banco.cpp'),
        'segmentos_fx5_sha256': SEG, 'crlf': crlf, 'lineas_diff': diff.count('\n'), 'sustituciones': len(R)}
(LAB / 'evidencia/preparacion_fx5.json').write_text(json.dumps(meta, indent=1), encoding='utf-8'); print(json.dumps(meta, indent=1))
