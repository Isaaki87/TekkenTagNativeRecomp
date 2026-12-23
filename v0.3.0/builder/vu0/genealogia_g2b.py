"""GENESIS-II H3: GENEALOGIA AUTONOMA de pipeline_g2b.inc. Re-ejecuta, en un ARENERO, los scripts ORIGINALES de cada etapa historica
(copias literales en originales/, hash registrado) sobre la salida LOCAL de 'vurecomp --vu0-exact'. Solo se sustituye el literal de la raiz
del proyecto (R/ROOT) por el arenero; ninguna otra linea de los scripts se modifica. Entradas: SOLO
  - <vu0_7a849.inc> : vurecomp --vu0-exact local con la imagen 7A849CC518A9087B (4 entradas)
  - <vu0_485cc.inc> : vurecomp --vu0-exact local con la imagen 485CC1C0F513796D (entradas 592/0/3120, como el registro phase48)
  - <vu_micro.cpp>  : runtime VU del proyecto (raiz a6189b9; = work/phase4-source salvo CRLF)
  - infra/ (codigo del proyecto y del donante GPL), parches/ (3 commits de infraestructura, sin codigo del juego)
NO usa como entrada: pipeline_g2b.inc historico, plantilla_g2b.inc, decoracion_p40.json, fuentes AOT historicas, evidencias phase17B/42.
Orden efectivo (git work/tekken-phase40-vu0diag, rama experimental/phase61e-vu0, y scripts posteriores):
  01 p20_prepare (fase 20: vu0_exact -> pipeline.inc + pipeline-runtime.cpp)   02 importacion phase40 (1f77ec6, literal)
  03 parche ad81576 (R4, OFF)   04 p17b_inventory (CFG/publicaciones desde vu0_exact local)   05 transform42 (P40 Dead MAC 7A849; intento 3)
  06 parches 6bc7043 + 64e13a5 (build de verificacion)   07 insert49 (AOT basico 485CC)   08 insert50 (C50: PGO-IR)
  09 insert61e2 (commit_packed 485CC)   10 transform61f (P40 Dead MAC 485CC)   11 F65perf_preparar (copia del blob = 8ce8cfc)
  12 build_fast fast3 (solo la parte del include)   13 gen_c1 (Native592 C1)   14 gen2 (G2b)
Uso: python genealogia_g2b.py <vu0_7a849.inc> <vu0_485cc.inc> <vu_micro.cpp> <arenero_nuevo>   -> <arenero>/genealogia.json"""
import sys, os, json, shutil, hashlib, pathlib, subprocess, re, time
H = pathlib.Path(__file__).resolve().parent; ORIG = H / 'originales'; INFRA = H / 'infra'; PAR = H / 'parches'
A7, A4, RT, SB = map(lambda p: pathlib.Path(p).resolve(), sys.argv[1:5])
# Validacion de entradas ANTES de generar (rechazo sin salida valida): cada .inc debe contener exactamente la imagen VU0 esperada
# (arreglo vu0_code_<CLAVE>[4096]; clave FNV-1a 64 recalculada y SHA-256 del catalogo de validacion) y el runtime, el hash conocido (LF).
CAT = json.loads((H.parent / 'genesis/catalogo.json').read_text(encoding='utf-8'))
def validar_inc(p, key):
    t = p.read_text(encoding='utf-8', errors='replace'); arr = re.findall(r'^static const std::uint8_t vu0_code_([0-9A-F]{16})\[4096\]=\{([^}]*)\}', t, re.M)
    if [k for k, _ in arr] != [key]: raise SystemExit(f'entrada incompatible {p.name}: se esperaba solo la imagen {key}, hay {[k for k, _ in arr]}')
    b = bytes(int(x, 0) for x in arr[0][1].replace('\n', '').split(',') if x.strip())
    h = 0xcbf29ce484222325
    for c in b: h = ((h ^ c) * 0x100000001b3) & 0xffffffffffffffff
    if len(b) != 4096 or '%016X' % h != key or hashlib.sha256(b).hexdigest() != CAT['vu0'][key]['sha256']: raise SystemExit(f'entrada incompatible {p.name}: imagen {key} no coincide con el catalogo')
validar_inc(A7, '7A849CC518A9087B'); validar_inc(A4, '485CC1C0F513796D')
if hashlib.sha256(RT.read_bytes().replace(b'\r\n', b'\n')).hexdigest() != 'a3690cc9bdd18fb8af88d0f6a90b5bfa9d4413f11b4bd18d3d92a40c65e0ef77': raise SystemExit('runtime vu_micro.cpp incompatible')
SB.mkdir(parents=True, exist_ok=False)
ROOTLIT = "@TTNR_SANDBOX@"   # literal historico de los scripts (se sustituye)
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
REP = {'entradas': {'vu0_7a849': sha(A7), 'vu0_485cc': sha(A4), 'vu_micro': sha(RT)}, 'scripts': {p.name: sha(p) for p in sorted(ORIG.iterdir())},
       'infra': {p.name: sha(p) for p in sorted(INFRA.iterdir())}, 'parches': {p.name: sha(p) for p in sorted(PAR.iterdir())}, 'etapas': []}
D = SB / 'work/tekken-phase40-vu0diag/diagnostic/phase40-vu0'; FI, FR = D / 'pipeline.inc', D / 'pipeline-runtime.cpp'
def etapa(n, nombre, salida):
    (SB / 'etapas').mkdir(exist_ok=True); shutil.copyfile(salida, SB / 'etapas' / f'{n:02d}_{nombre}{pathlib.Path(salida).suffix}')  # instantanea por etapa
    REP['etapas'].append({'n': n, 'etapa': nombre, 'salida': str(pathlib.Path(salida).relative_to(SB)), 'sha256': sha(salida)}); print(f'{n:02d} {nombre}: {sha(salida)[:16]}', flush=True)
def script(name, dest, cwd=None, args=()):
    t = (ORIG / name).read_text(encoding='utf-8'); n = t.count(ROOTLIT)
    t = t.replace(ROOTLIT, SB.as_posix()); dest = pathlib.Path(dest); dest.parent.mkdir(parents=True, exist_ok=True); dest.write_text(t, encoding='utf-8')
    r = subprocess.run([sys.executable, '-I', str(dest), *args], cwd=str(cwd or SB), capture_output=True, text=True)
    (SB / 'registros').mkdir(exist_ok=True); (SB / 'registros' / (dest.stem + '.log')).write_text(r.stdout + r.stderr, encoding='utf-8')
    if r.returncode: raise SystemExit(f'{name} fallo (rc {r.returncode}); ver {SB / "registros" / (dest.stem + ".log")}')
    return n
def aplicar_diff(lines, patch, reverse):
    """aplicador unificado minimo y ESTRICTO (sin desplazamiento ni tolerancia): cada fragmento debe coincidir exactamente en su posicion"""
    hunks = []; pl = patch.split('\n'); i = 0
    while i < len(pl):
        m = re.match(r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@', pl[i]); i += 1
        if not m: continue
        no, nn = int(m[2] or 1), int(m[4] or 1); body = []   # se consumen EXACTAMENTE las lineas que declara la cabecera
        while no > 0 or nn > 0:
            l = pl[i]; i += 1
            if l.startswith('\\'): continue
            body.append(l); no -= l[0] in ' -'; nn -= l[0] in ' +'
        hunks.append([int(m[1]), int(m[3]), body])
    out = list(lines); delta = 0
    for a, b, body in hunks:
        old = [x[1:] for x in body if x[0] in ' -'] ; new = [x[1:] for x in body if x[0] in ' +']
        if reverse: old, new, a = new, old, b
        at = a - 1 + delta
        if out[at:at + len(old)] != old: raise SystemExit(f'parche no aplica en la linea {a}')
        out[at:at + len(old)] = new; delta += len(new) - len(old)
    return out
def parche(name, reverse=False):
    t = FI.read_bytes().decode(); crlf = '\r\n' in t
    out = '\n'.join(aplicar_diff(t.replace('\r\n', '\n').split('\n'), (PAR / name).read_text(encoding='utf-8').replace('\r\n', '\n'), reverse))
    FI.write_bytes((out.replace('\n', '\r\n') if crlf else out).encode())
# 01 fase 20
P4 = SB / 'work/phase4-source'; (P4 / 'generated/vu0').mkdir(parents=True); (P4 / 'runtime/src').mkdir(parents=True)
shutil.copyfile(A7, P4 / 'generated/vu0/vu0_exact.inc'); shutil.copyfile(RT, P4 / 'runtime/src/vu_micro.cpp')
P20 = SB / 'p20'; (P20 / 'src').mkdir(parents=True)
for f in ('simd_mul_donor.inc', 'packed_add.inc', 'packed_add_search.inc', 'packed_commit.inc'): shutil.copyfile(INFRA / f, P20 / 'src' / f)
script('p20_prepare.py', P20 / 'scripts/prepare.py'); etapa(1, 'p20_prepare', P20 / 'src/pipeline.inc')
# 02 importacion literal (1f77ec6: 'import phase20 VU0 pipeline sources verbatim')
D.mkdir(parents=True); shutil.copyfile(P20 / 'src/pipeline.inc', FI); shutil.copyfile(P20 / 'src/pipeline-runtime.cpp', FR); etapa(2, 'importacion_phase40', FI)
parche('ad81576.patch'); etapa(3, 'parche_ad81576_R4', FI)
(SB / 'outputs/phase17b/evidence').mkdir(parents=True); script('p17b_inventory.py', SB / 'outputs/phase17b/analysis/inventory.py'); etapa(4, 'p17b_inventory_CFG', SB / 'outputs/phase17b/evidence/CFG-publications.json')
script('transform42.py', SB / 'outputs/phase42/scripts/transform42.py'); etapa(5, 'transform42', FI)
# 06: la version FINAL de transform42.py (sha en genealogia.json) ya incluye los commits de infraestructura 6bc7043 y 64e13a5 (build de
#     verificacion P40_DEAD_MAC_VERIFY, OFF). La rama de G2b (experimental/phase61e-vu0) parte de 67e7ea8, ANTERIOR a esos commits:
#     se revierten ambos parches (git apply -R) para obtener exactamente la entrada de insert49.
parche('64e13a5.patch', reverse=True); parche('6bc7043.patch', reverse=True); etapa(6, 'revertir_6bc7043_64e13a5_rama_61e', FI)
(SB / 'outputs/phase49/gen').mkdir(parents=True); shutil.copyfile(A4, SB / 'outputs/phase49/gen/vu0_485CC_exact.inc')
script('insert49.py', SB / 'outputs/phase49/scripts/insert49.py'); etapa(7, 'insert49', FI)
script('insert50.py', SB / 'outputs/phase50/scripts/insert50.py'); etapa(8, 'insert50', FI)
script('insert61e2.py', SB / 'outputs/phase61/scripts/insert61e2.py'); etapa(9, 'insert61e2', FI)
script('transform61f.py', SB / 'outputs/phase61/scripts/transform61f.py'); etapa(10, 'transform61f', FI)
# 11 F65perf_preparar: inc = 'git show 8ce8cfc:...pipeline.inc' (blob LF) escrito con open('x', encoding='utf-8') en modo texto (CRLF en Windows)
P65 = SB / 'outputs/phase65'; P65.mkdir(parents=True)
with (P65 / 'F65perf_pipeline.inc').open('x', encoding='utf-8') as f: f.write(FI.read_bytes().decode().replace('\r\n', '\n'))
etapa(11, 'F65perf_pipeline', P65 / 'F65perf_pipeline.inc')
# 12 build_fast.py 'fast3', parte del include (lineas 16-24 y 31 del original, literales; la compilacion no se ejecuta)
inc = (P65 / 'F65perf_pipeline.inc').read_bytes().decode()
n_t = inc.count('target("avx2")'); inc = inc.replace('target("avx2")', 'target("avx2,fma")')
for name in ('exact_mul4', 'exact_add4'):
    d = f'Reg128 {name}(Reg128 a, Reg128 b) {{'; assert inc.count(d) == 1, name; inc = inc.replace(d, f'Reg128 {name}_ref(Reg128 a, Reg128 b) {{')
anchor = 'static inline __attribute__((always_inline,target("avx2,fma"))) Reg128 exact_sub4('; assert inc.count(anchor) == 1
fast = (INFRA / 'fast_kernels.inc').read_text(); inc = inc.replace(anchor, fast + '\n' + anchor)
F3 = SB / 'outputs/claude/rescate/build/fast3'; F3.mkdir(parents=True); (F3 / 'pipeline.inc').write_bytes(inc.encode()); etapa(12, 'build_fast_fast3_include', F3 / 'pipeline.inc')
N5 = SB / 'outputs/native592'
script('gen_c1.py', N5 / 'gen_c1.py', cwd=N5); etapa(13, 'gen_c1', N5 / 'src/pipeline_c1.inc')
script('gen2.py', N5 / 'ofensiva2/gen2.py', cwd=N5 / 'ofensiva2'); etapa(14, 'gen2_g2b', N5 / 'src/pipeline_g2b.inc')
REP['g2b_sha256'] = sha(N5 / 'src/pipeline_g2b.inc')
(SB / 'genealogia.json').write_text(json.dumps(REP, indent=1), encoding='utf-8'); print('G2b', REP['g2b_sha256'])
