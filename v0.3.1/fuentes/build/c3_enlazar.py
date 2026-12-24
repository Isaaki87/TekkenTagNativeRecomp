"""CIERRE F3 - reenlace COMPLETO del motor v0.2.0 (1eae89cb) desde objetos recompilados desde cero:
 15 sueltos (F2 rebuild + F3: vu1_table, p61_sio2 desde 7edebc1, profile_win), version.res, 54 unidades EE (F3), ps2game.lib y ps2runtime.lib
 rearchivadas con llvm-ar a partir de los miembros recompilados (mismo orden y nombres). Unica excepcion documentada: el miembro
 ps2runtime vu_micro.cpp.obj (NO enlazado: lo sustituye vu_micro.obj de VU0 Express) se toma del original.
 Receta literal C7/link.cmd. Compara con el motor publicado normalizando TimeDateStamp/CheckSum/RSDS (como F2)."""
import hashlib, json, pathlib, re, shutil, struct, subprocess, sys
O = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\outputs'); LAB = O / 'cierre_f3'; E = LAB / 'enlace'; F2 = O / 'cierre_f2'
AR = r'C:\Program Files\LLVM\bin\llvm-ar.exe'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
ENGINE = O / 'cierre_f1/paquete/TekkenTagNativeRecomp-v0.2.0-cand9-RL-win64/bin/TekkenTag.exe'; assert sha(ENGINE).startswith('1eae89cb')
assert not E.exists(); E.mkdir()
libs = json.load(open(LAB / 'libs_reconstruccion.json', encoding='utf-8')); rt = {r['i']: r for r in json.load(open(LAB / 'runtime_reconstruccion.json', encoding='utf-8'))}
units = {r['unidad']: r for r in json.load(open(LAB / 'unidades_reconstruccion.json', encoding='utf-8'))}
origen = {}
def archive(name, members):
    d = E / (name + '_miembros'); args = []
    for i, (n, src) in enumerate(members):
        m = d / f'{i:03d}' / n; m.parent.mkdir(parents=True); shutil.copy2(src, m); args.append(str(m))
    rsp = E / (name + '.ar.rsp'); rsp.write_text('\n'.join('"' + a + '"' for a in args))
    out = E / (name + '.lib'); subprocess.run([AR, 'qcs', str(out), '@' + str(rsp)], check=True); return out
gm = []
for m in libs['ps2game']:
    src = LAB / 'limpio/ps2game' / f"{m['i']:03d}_{m['miembro']}"; assert src.exists(), src; gm.append((m['miembro'], src))
    origen[f"ps2game[{m['i']}] {m['miembro']}"] = m['estado']
rm = []
for m in libs['ps2runtime']:
    r = rt[m['i']]
    if r['estado'] == 'EQUIVALENTE' and r.get('receta', 'build-phase4') != 'build-phase4': src = LAB / 'limpio/runtime' / f"{m['i']:03d}_{r['receta']}_{m['miembro']}"
    elif m['estado'] == 'EQUIVALENTE': src = LAB / 'limpio/ps2runtime' / f"{m['i']:03d}_{m['miembro']}"
    else: src = LAB / 'miembros/ps2runtime' / f"{m['i']:03d}_{m['miembro']}"; assert m['miembro'] == 'vu_micro.cpp.obj'
    assert src.exists(), src; rm.append((m['miembro'], src)); origen[f"ps2runtime[{m['i']}] {m['miembro']}"] = 'ORIGINAL (no enlazado)' if 'miembros' in str(src) else 'EQUIVALENTE'
game = archive('ps2game', gm); runtime = archive('ps2runtime', rm)
lk = (O / 'filo_suave_f4/build/C7/link.cmd').read_text(); sust = {}
def rep(old, new):
    global lk; assert lk.count(old) == 1, old; lk = lk.replace(old, str(new)); sust[old] = str(new)
for n in ('main', 'window', 'vu_micro', 'p61_vu1_doblefilo', 'gpu_aa7', 'system_v7', 'libs_v7', 'gs_wgsl_esc', 'gs_c1', 'vif_x', 'dmac_x', 'blit_esc'):
    old = [t.strip('"') for t in re.findall(r'"[^"]+\\' + n + r'\.obj"', lk)]; assert len(old) == 1, n; rep(old[0], F2 / 'rebuild' / (n + '.obj'))
rep(str(O / 'phase61/build-61e4dm/e4dm/vu1_table.cpp.obj'), LAB / 'limpio/ps2game/057_vu1_table.cpp.obj')
rep(str(O / 'phase61/build-61e4dm/e4dm/p61_sio2.cpp.obj'), LAB / 'sio2/p61_sio2.cpp.obj')
rep(str(O / 'phase28/B0/host/profile_win.cpp.obj'), LAB / 'limpio/sueltos/build-phase4_profile_win.cpp.obj')
rep(str(O / 'technical_preview_2_rc2/build/version.res'), LAB / 'limpio/sueltos/build-phase4_version.res')
rep(str(O / 'phase61/build-61e4dm/e4dm/ps2game.lib'), game); rep(str(O / 'phase74/F74/ps2runtime.lib'), runtime)
rsp = (O / 'technical_preview_2_rc2/build/units.rsp').read_text(); n_u = 0
for u, r in units.items():
    assert r['estado'] == 'EQUIVALENTE', u; new = LAB / 'limpio/unidades' / f"{r['i']:02d}_{pathlib.PurePath(u.replace(chr(92), '/')).name}"; assert new.exists(), new
    assert rsp.count(u) == 1, u; rsp = rsp.replace(u, new.as_posix()); n_u += 1
(E / 'units.rsp').write_text(rsp); rep(str(O / 'technical_preview_2_rc2/build/units.rsp'), E / 'units.rsp')
lk = lk.replace(str(O / 'filo_suave_f4/build/C7'), str(E)); (E / 'link.cmd').write_text(lk)
left = [t for t in re.findall(r'"[^"]+\.(?:obj|lib|res)"', lk) if 'cierre_f' not in t and 'work\\deps' not in t and 'work/deps' not in t]
p = subprocess.run(['cmd', '/c', str(E / 'link.cmd')], capture_output=True, text=True, errors='replace'); (E / 'link.log').write_text(p.stdout + p.stderr)
exe = E / 'TekkenTag.exe'; assert p.returncode == 0 and exe.exists(), (p.stdout + p.stderr)[-1500:]
sys.path.insert(0, str(F2))
def norm(b):
    b = bytearray(b); pe = struct.unpack_from('<I', b, 0x3C)[0]; b[pe + 8:pe + 12] = bytes(4); opt = pe + 24; b[opt + 64:opt + 68] = bytes(4)
    nsec = struct.unpack_from('<H', b, pe + 6)[0]; osz = struct.unpack_from('<H', b, pe + 20)[0]; dd = opt + 112; rva, size = struct.unpack_from('<II', b, dd + 6 * 8); secs = pe + 24 + osz
    def off(r):
        for i in range(nsec):
            s = secs + 40 * i; vs, va = struct.unpack_from('<II', b, s + 8); raw = struct.unpack_from('<I', b, s + 20)[0]
            if va <= r < va + max(vs, 1): return raw + r - va
    o = off(rva)
    for k in range(size // 28):
        e = o + 28 * k; b[e + 4:e + 8] = bytes(4); typ, sz, _, praw = struct.unpack_from('<IIII', b, e + 12)
        if typ in (2, 16): b[praw:praw + sz] = bytes(sz)
    return bytes(b)
a, b = ENGINE.read_bytes(), exe.read_bytes(); na, nb = norm(a), norm(b)
res = {'sha_publicado': sha(ENGINE), 'sha_reenlazado': sha(exe), 'tamanos': [len(a), len(b)], 'bytes_distintos_crudos': sum(x != y for x, y in zip(a, b)),
       'equivalente_normalizado': len(a) == len(b) and na == nb, 'entradas_no_recompiladas_en_link': left, 'unidades_ee': n_u, 'sustituciones': sust, 'miembros': origen,
       'sha_ps2game_rearchivada': sha(game), 'sha_ps2runtime_rearchivada': sha(runtime)}
json.dump(res, open(LAB / 'reenlace_completo.json', 'w', encoding='utf-8'), indent=1)
print({k: v for k, v in res.items() if k not in ('sustituciones', 'miembros')})
