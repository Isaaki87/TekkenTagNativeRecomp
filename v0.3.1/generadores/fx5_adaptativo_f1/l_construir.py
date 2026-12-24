"""FX5 ADAPTATIVO F1 — motor L = motor PUBLICADO v0.2.0 (C7, 1eae89cb, fuente filo_suave_f4/build/gpu_aa7.cpp, solo lectura) + PS2_FX5_LEVEL.
Unico cambio de comportamiento: en el vaciado por feedback, la omision FX5 (fx5::bbox_free) solo se aplica con nivel 2.
  PS2_FX5_LEVEL ausente o cualquier valor distinto de 0 -> nivel 2 (Optimizado = v0.2.0). "1" esta RESERVADO: se trata como 2 y se avisa.
  PS2_FX5_LEVEL=0 -> nivel 0 (Compatibilidad: regla de vaciado anterior a FX5, la de la v0.1.0).
El nivel se lee una sola vez al arrancar (determinista durante toda la ejecucion). Sin DECODE_MULTI, raster, upload ni otras optimizaciones.
Salida: fx5_adaptativo_f1/build/L/TekkenTag.exe (mismo link.cmd de C7; solo se sustituye gpu_aa7.obj)."""
import hashlib, json, pathlib, subprocess
LAB = pathlib.Path(__file__).resolve().parent; O = LAB.parent; F4 = O / 'filo_suave_f4/build'; B = LAB / 'build'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
assert sha(F4 / 'C7/TekkenTag.exe') == sha(O / 'cierre_final/paquete/TekkenTagNativeRecomp-v0.2.0-win64/bin/TekkenTag.exe'), 'C7 != motor publicado'
SRC = F4 / 'gpu_aa7.cpp'; assert sha(SRC).startswith('be984ac2ad107bb4')
t = SRC.read_text(encoding='utf-8')
def rep(a, b):
    global t
    assert t.count(a) == 1, (t.count(a), a[:90]); t = t.replace(a, b)
rep('}  // namespace fx5\n', '''}  // namespace fx5
// FX5 ADAPTATIVO F1: politica de vaciado por feedback. 2 = Optimizado (FX5, predeterminado, igual que v0.2.0); 0 = Compatibilidad
// (sin la omision FX5: regla anterior). 1 (Equilibrado) esta reservado y se trata como 2. Se lee una vez al arrancar.
int fx5_level() {
    static const int level = [] {
        const char *e = std::getenv("PS2_FX5_LEVEL");
        const int v = (e && std::strcmp(e, "0") == 0) ? 0 : 2;
        if (e && std::strcmp(e, "0") != 0 && std::strcmp(e, "2") != 0) std::fprintf(stderr, "[fx5] PS2_FX5_LEVEL=%s no disponible; se usa 2\\n", e);
        std::fprintf(stderr, "[fx5] level=%d\\n", v);
        return v;
    }();
    return level;
}
''')
rep('&& !fx5::bbox_free(setup, rect)) emit_all();', '&& !(fx5_level() == 2 && fx5::bbox_free(setup, rect))) emit_all();')
B.mkdir(parents=True, exist_ok=True); (B / 'gpu_fx5l.cpp').write_text(t, encoding='utf-8', newline='\n')
ov = json.loads((F4 / 'gpu-overlay-aa7.json').read_text()); ov['roots'][0]['external-contents'] = str(B / 'gpu_fx5l.cpp'); (B / 'gpu-overlay-fx5l.json').write_text(json.dumps(ov))
c = (F4 / 'gpu_aa7.cmd').read_text()
assert c.count(str(F4 / 'gpu-overlay-aa7.json')) == 1 and c.count((F4 / 'gpu_aa7.obj').as_posix()) == 1
c = c.replace(str(F4 / 'gpu-overlay-aa7.json'), str(B / 'gpu-overlay-fx5l.json')).replace((F4 / 'gpu_aa7.obj').as_posix(), (B / 'gpu_fx5l.obj').as_posix())
(B / 'gpu_fx5l.cmd').write_text(c); r = subprocess.run(['cmd', '/c', str(B / 'gpu_fx5l.cmd')], capture_output=True, text=True, errors='replace')
(B / 'gpu_fx5l.log').write_text(r.stdout + r.stderr); assert r.returncode == 0 and (B / 'gpu_fx5l.obj').exists(), (r.stdout + r.stderr)[-3000:]
lk = (F4 / 'C7/link.cmd').read_text(); assert lk.count(str(F4 / 'gpu_aa7.obj')) == 1
lk = lk.replace(str(F4 / 'gpu_aa7.obj'), str(B / 'gpu_fx5l.obj')).replace(str(F4 / 'C7'), str(B / 'L'))
(B / 'L').mkdir(exist_ok=True); (B / 'L/link.cmd').write_text(lk)
r = subprocess.run(['cmd', '/c', str(B / 'L/link.cmd')], capture_output=True, text=True, errors='replace'); (B / 'L/link.log').write_text(r.stdout + r.stderr)
exe = B / 'L/TekkenTag.exe'; assert r.returncode == 0 and exe.exists(), (r.stdout + r.stderr)[-3000:]
import difflib
diff = ''.join(difflib.unified_diff(SRC.read_text(encoding='utf-8').splitlines(True), t.splitlines(True), 'gpu_aa7.cpp (v0.2.0)', 'gpu_fx5l.cpp'))
(B / 'parche_fx5l.diff').write_text(diff, encoding='utf-8', newline='\n')
res = {'base_gpu_aa7': sha(SRC), 'gpu_fx5l_cpp': sha(B / 'gpu_fx5l.cpp'), 'gpu_fx5l_obj': sha(B / 'gpu_fx5l.obj'), 'L': sha(exe), 'C7_v020': sha(F4 / 'C7/TekkenTag.exe'),
       'lineas_diff': diff.count('\n')}
(B / 'construccion.json').write_text(json.dumps(res, indent=1)); print(json.dumps(res, indent=1))
