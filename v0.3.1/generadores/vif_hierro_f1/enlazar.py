"""VIF DE HIERRO F1 - enlaza variantes sobre la receta de cand3-VX (vu0_express_f1/build2/link.cmd), con objetos vif/dmac propios delante de ps2runtime.lib.
R = reproduccion (vif/dmac originales recompilados): control de que el enlace con objetos explicitos equivale a cand3-VX."""
import pathlib, subprocess, hashlib, json
L = pathlib.Path(__file__).resolve().parent; O = L.parent
LK = (O / 'vu0_express_f1/build2/link.cmd').read_text()
LIB = '"' + str(O / 'phase74/F74/ps2runtime.lib') + '"'
B2 = O / 'vu0_express_f1/build2'
EXE, PS2 = str(B2 / 'bin' / 'TekkenTag.exe'), str(B2 / 'ps2run')
assert LK.count(LIB) == 1 and LK.count(EXE) == 1, (LK.count(LIB), LK.count(EXE))
V = {'X': ['vif_x.obj', 'dmac_x.obj'], 'D': ['vif_d.obj', 'dmac_x.obj'], 'XV1': ['vif_x.obj', 'dmac_o.obj'], 'XV23': ['vif_o.obj', 'dmac_x.obj'], 'R': ['vif_o.obj', 'dmac_o.obj']}
out = {}
for v, objs in V.items():
    d = L / 'build' / v; d.mkdir(exist_ok=True)
    lk = LK.replace(LIB, ' '.join('"' + str(L / 'build' / o) + '"' for o in objs) + ' ' + LIB).replace(EXE, str(d / 'TekkenTag.exe')).replace(PS2, str(d / 'ps2run'))
    assert lk.count(str(B2)) == 1 and str(B2 / 'vu_micro.obj') in lk, v   # solo queda el vu_micro.obj de cand3
    (d / 'link.cmd').write_text(lk)
    r = subprocess.run(['cmd', '/c', str(d / 'link.cmd')], capture_output=True, text=True, errors='replace'); (d / 'link.log').write_text(r.stdout + r.stderr)
    assert r.returncode == 0, (v, r.stderr[-800:])
    out[v] = hashlib.sha256((d / 'TekkenTag.exe').read_bytes()).hexdigest()
(L / 'build/enlace.json').write_text(json.dumps(out, indent=1)); print(json.dumps(out, indent=1))
