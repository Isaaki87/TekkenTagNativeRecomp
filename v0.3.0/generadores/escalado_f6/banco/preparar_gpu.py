"""GS VIII — copia de gs_exorcista/banco/preparar_gpu.py (GS VII) con salida en gs_certificacion/build: copia de LABORATORIO de gpu.cpp v0.1.0 + FX5 literal de GS VI.
1) Verifica el SHA de v0.1.0 y aplica sustituciones con anclas unicas (cada una debe aparecer una sola vez).
2) Extrae LITERALMENTE de gs_fantasmas/banco/fx_hook.inc el codigo FX5 (tablas de bloques, geo, paginas logicas,
   bbox_free) a build/exo_fx5.inc y registra el SHA de cada segmento: la regla B es exactamente la medida en GS VI.
Con politica A (0) todos los ganchos dejan intacto el comportamiento original (solo cuentan)."""
import hashlib, pathlib, difflib, json, re
LAB = pathlib.Path(__file__).resolve().parent.parent
OUT = LAB.parent
SRC = OUT / 'publicacion/operacion_github/repositorio_preparado/TekkenTagNativeRecomp/engine/fuentes/motor/runtime/src/gs/gpu/gpu.cpp'
SHA = '4194bdf54010496881022696b497086c3ed37eb7ac6a219120ea0736fb8c7a44'
raw = SRC.read_bytes()
assert hashlib.sha256(raw).hexdigest() == SHA, 'gpu.cpp v0.1.0 no coincide'
ORIG = raw.decode('utf-8').replace('\r\n', '\n')
t = ORIG
R = [
    ('std::uint32_t snapshot_batch(std::uint32_t prims, std::uint32_t &lo,', '#include "exorcista.inc"\nstd::uint32_t snapshot_batch(std::uint32_t prims, std::uint32_t &lo,'),
    ('    note_raster(prims, tiles, total, snapshot);\n', '    note_raster(prims, tiles, total, snapshot);\n    exo::on_note(prims, tiles, total, snapshot);\n'),
    ('                    if (frame || (b.zwrite && used.overlaps(b.z_range.lo, b.z_range.hi))) emit_all();',
     '                    if ((frame || (b.zwrite && used.overlaps(b.z_range.lo, b.z_range.hi))) && !exo::skip(setup, rect)) emit_all();'),
    ('    Batch &b = g_batch;\n    const bool zte = flags & 512u;', '    Batch &b = g_batch;\n    exo::pre_draw();\n    const bool zte = flags & 512u;'),
    ('        profile_submit();\n        return;\n    }\n    ensure_capacity();\n    wgpuQueueWriteBuffer(g_queue, g_data, 0, g_arena.data(), g_arena.size() * 4);',
     '        profile_submit();\n        return;\n    }\n    exo::on_submit();\n    ensure_capacity();\n    wgpuQueueWriteBuffer(g_queue, g_data, 0, g_arena.data(), g_arena.size() * 4);'),
    ('    if (measure) cd.timestampWrites = &writes;\n    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);',
     '    if (measure) cd.timestampWrites = &writes;\n    exo::on_pass(cd);\n    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(enc, &cd);'),
    ('    if (batch_conflict(op.range, op.clut)) emit_all();', '    if (batch_conflict(op.range, op.clut) && !exo::mut_upload()) emit_all();'),
    ('    lo = hi = stride = run = 0;\n    if (g_batch_reads.empty()) return 0;', '    lo = hi = stride = run = 0;\n    if (exo::mut_snapshot()) return 0;\n    if (g_batch_reads.empty()) return 0;'),
]
for a, b in R:
    n = t.count(a)
    assert n == 1, f'ancla {n} veces: {a[:70]!r}'
    t = t.replace(a, b)
B = LAB / 'build'; B.mkdir(exist_ok=True)
(B / 'gpu_exo.cpp').write_text(t, encoding='utf-8', newline='\n')
diff = ''.join(difflib.unified_diff(ORIG.splitlines(True), t.splitlines(True), 'gpu.cpp (v0.1.0)', 'build/gpu_exo.cpp'))
(LAB / 'evidencia').mkdir(exist_ok=True)
(LAB / 'evidencia/parche_gpu_exo.diff').write_text(diff, encoding='utf-8', newline='\n')
# ---- FX5 literal desde GS VI ----
h = (OUT / 'gs_fantasmas/banco/fx_hook.inc').read_text(encoding='utf-8')
def seg(start, stop):
    i = h.index(start); j = h.index(stop, i)
    return h[i:j]
segs = {
    'tablas_geo': seg('const unsigned char kB32', '// bloque fisico'),
    'paginas': seg('inline void set_page', 'void mark('),
    'logical_pages': seg('template <class F> inline void logical_pages', 'inline void dblk_mark'),
    'bbox_free': seg('u64 n_refine = 0;', 'struct WriteInfo'),
}
inc = '// generado por preparar_gpu.py: copia LITERAL de gs_fantasmas/banco/fx_hook.inc (regla FX5 de GS VI)\n' + ''.join(segs.values())
(B / 'exo_fx5.inc').write_text(inc, encoding='utf-8', newline='\n')
meta = {'gpu_exo_sha256': hashlib.sha256(t.encode()).hexdigest(), 'fx_hook_inc_gs_vi_sha256': hashlib.sha256((OUT / 'gs_fantasmas/banco/fx_hook.inc').read_bytes()).hexdigest(),
        'segmentos_fx5_sha256': {k: hashlib.sha256(v.encode()).hexdigest() for k, v in segs.items()}, 'sustituciones': len(R), 'lineas_diff': diff.count('\n')}
(LAB / 'evidencia/preparacion_gpu.json').write_text(json.dumps(meta, indent=1), encoding='utf-8')
print(json.dumps(meta, indent=1))
