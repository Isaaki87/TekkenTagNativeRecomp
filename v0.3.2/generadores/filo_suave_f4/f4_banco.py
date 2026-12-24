"""FILO SUAVE F4 - certificacion de cand7-AA (C7 = filo_suave_f4/build/C7), derivado de progresivo_f3/f3_banco.py. Original:
PROGRESIVO NATIVO F3 - certificacion de cand6 (C6 = progresivo_f3/build/C6 75d7bc0b). Copia de progresivo_f2/p2_banco_final.py con:
binario C6 (motor distribuible sin ganchos de laboratorio) y etapa 'cert': Nieve, modos 1/(2,1)/x4, C6 con PS2_PROG desactivado (S*) y activado (Q*), intercalados.
Referencia cand5 (E) = runs existentes progresivo_f2/runs/p2modos-NI-S*-E-r1 (no se repiten). Uso: python f3_banco.py cert 1"""
import json, pathlib, sys, datetime, hashlib
LAB = pathlib.Path(__file__).resolve().parent; O = LAB.parent
F4SRC = (O / 'reloj_hierro_f4/f4_ejecutar.py').read_text(encoding='utf-8'); cut = F4SRC.index("PLANES = json.loads((LAB / 'planes_f4.json')")
stage = sys.argv[1]; rep = sys.argv[2] if len(sys.argv) > 2 else '1'
(LAB / 'registros').mkdir(exist_ok=True); (LAB / 'runs').mkdir(exist_ok=True)
G = {'__file__': str(LAB / 'f7_ejecutar.py'), '__name__': 'f4lib'}
sys.argv = ['f4lib', stage, rep]; exec(compile(F4SRC[:cut], 'f4lib', 'exec'), G)
G['G']['F2']['LOG'] = LAB / f"registros/vx_{stage}_r{rep}_{datetime.datetime.now():%Y%m%d-%H%M%S}.log"
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
CAND = O / 'vu0_express_f2/paquete/TekkenTagNativeRecomp-v0.2.0-cand3-VX-win64/bin/TekkenTag.exe'; CAND_SHA = '52839546d2f2f40f481a4505b84f205a961f9d3c1c3510f7b3af7f1c2f46aeac'
assert sha(CAND) == CAND_SHA
OGRE = '575cbfaed93a7b366c4d7c0c56e2aa14a3672533541f22bf7b520e63d2b53380'
EXES = {"E": "ffd2c983446cc83022df31cbf5c1c754eeb1272a30917fa52ddce2ad312b232b", "C6": "75d7bc0b480737536c900b203ee4bfbde660f4bf541eb5e1a7bf020b70231929", "C7": "1eae89cbeb5e65c2e5739393bf5d46a7fd41ffa311134cdc25bab7694b66ba76"}
def exe_of(v):
    if v == 'C': return CAND, CAND_SHA
    p = (O / 'escalado_f7/build/E/TekkenTag.exe') if v == 'E' else ((O / 'progresivo_f3/build/C6/TekkenTag.exe') if v == 'C6' else (LAB / 'build' / v / 'TekkenTag.exe')); assert sha(p) == EXES[v], v; return p, EXES[v]
def patch(ns, depth=0):   # sustituye exe_of/state_of en todos los espacios de nombres de la cadena
    if depth > 6: return
    if 'exe_of' in ns: ns['exe_of'] = exe_of
    if 'state_of' in ns and not getattr(ns['state_of'], '_f7', False):
        orig = ns['state_of']
        def st(scene, _o=orig):
            if scene == 'ogre':
                p = O.parent / 'storage/savestates-v1/objects' / f'{OGRE}.blob'; assert sha(p) == OGRE; return p, OGRE
            return _o(scene)
        st._f7 = True; ns['state_of'] = st
    if 'SC' in ns and isinstance(ns['SC'], dict) and 'nieve' in ns['SC']:
        ns['SC']['ogre'] = ('estado-gestionado-ogre-f18987', 18987); ns['SC']['templo'] = ('gpu-templo_ref', 3912)
    for v in list(ns.values()):
        if isinstance(v, dict) and '__name__' in v: patch(v, depth + 1)
patch(G)
log, bench, ARMS, ESC = G['log'], G['bench'], G['ARMS'], G['ESC']
ARMS.update({'P0': {}, 'P0off': {'PS2_VU0_B1C': '0'}})
ESC.update({'OG': ('ogre', 'todos', False, {}), 'NI': ('nieve', 'todos', False, {}), 'BR': ('brasil', 'todos', False, {}), 'TE': ('templo', 'todos', False, {}),
            'OG2': ('ogre', '2C4T', False, {}), 'NI2': ('nieve', '2C4T', False, {})})
MODOS = {'S1': '1', 'S21': '2x1', 'S2': '2', 'S32': '3x2', 'S3': '3', 'S43': '4x3', 'S4': '4'}
for k, v in MODOS.items(): ARMS[k] = {} if v == '1' else {'PS2_SCALE': v}
for k, v in MODOS.items(): ARMS['Q' + k[1:]] = dict(ARMS[k], PS2_PROG='1')
for k, v in {'S12': '1x2', 'S24': '2x4'}.items(): ARMS[k] = {'PS2_SCALE': v}
for k in ('S1', 'S12', 'S24', 'Q1'): ARMS['F' + k] = dict(ARMS[k], PS2_FXAA='1')
nf = 600; plan = []
if stage == 'aa':   # cand7: Nieve x1 off/FXAA, (1,2), (2,4)+FXAA, progresivo+FXAA; Templo x1 off/FXAA
    plan = [('NI', 'C7', 'S1'), ('NI', 'C7', 'FS1'), ('NI', 'C7', 'S12'), ('NI', 'C7', 'FS24'), ('NI', 'C7', 'FQ1'), ('TE', 'C7', 'S1'), ('TE', 'C7', 'FS1')]
if stage == 'cert':   # C6 off/on intercalado en 3 modos
    for m in ('S1', 'S21', 'S4'): plan += [('NI', 'C6', m), ('NI', 'C6', 'Q' + m[1:])]
if stage == 'modos':   # Nieve todos los nucleos: E (C1) frente a P2 progresivo en los 7 modos de cand5, intercalados
    for m in MODOS: plan += [('NI', 'E', m), ('NI', 'P2', 'Q' + m[1:])]
if stage == 'modosfin':   # relevo: solo P2 final en los 7 modos
    for m in MODOS: plan += [('NI', 'P2', 'Q' + m[1:])]
log(f"PREFLIGHT FILO SUAVE F4 {stage} rep {rep}: {len(plan)} procesos x {nf} cuadros (~{len(plan) * 40 // 60 + 1} min); estados nuevos 0 (estado final solo hash, temporal con ticket); secuencial: {plan}")
for e, b, a in plan:
    bench(f'f3{stage}-{e}-{a}-{b}-r{rep}', a, e, nf=nf, build=b)
log('FIN')
