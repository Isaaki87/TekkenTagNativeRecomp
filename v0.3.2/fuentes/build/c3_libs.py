"""CIERRE F3 - reconstruccion de ps2game.lib (phase61 e4dm) y ps2runtime.lib (phase74 F74) enlazadas en cand9.
Para cada miembro (orden y duplicados preservados) se obtiene el comando exacto de work/build-phase4 con `ninja -t commands -s`, se compila
a un directorio limpio (cwd = build-phase4, como CMake) y se compara con el miembro ignorando solo la marca de tiempo COFF.
Los miembros sustituidos en fases posteriores se reportan como DISTINTO para rastrear su receta. No modifica nada fuera de cierre_f3."""
import hashlib, json, pathlib, re, subprocess, sys, time
R = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = R / 'outputs'; LAB = O / 'cierre_f3'
BP4 = R / 'work/build-phase4'; AR = r'C:\Program Files\LLVM\bin\llvm-ar.exe'; NINJA = 'ninja'
sha = lambda b: hashlib.sha256(b).hexdigest()
LIBS = {'ps2game': O / 'phase61/build-61e4dm/e4dm/ps2game.lib', 'ps2runtime': O / 'phase74/F74/ps2runtime.lib'}
nj = (BP4 / 'build.ninja').read_text(errors='replace')
def lib_edge(name):
    m = re.search(r'^build ' + name + r'\.lib: \S+ (.*)$', nj, re.M); return [x for x in m.group(1).split() if x.endswith('.obj')]
def coff_eq(a, b):
    ts = range(8, 12) if a[2:4] == b'\xff\xff' else range(4, 8)
    return len(a) == len(b) and all(a[i] == b[i] or i in ts for i in range(len(a)))
out = {}
for lib, path in LIBS.items():
    D = LAB / 'miembros' / lib; D.mkdir(parents=True, exist_ok=True); CL = LAB / 'limpio' / lib; CL.mkdir(parents=True, exist_ok=True)
    names = subprocess.run([AR, 't', str(path)], capture_output=True, text=True).stdout.split()
    edge = lib_edge(lib); res = []; seen = {}
    assert len(edge) == len(names), (lib, len(edge), len(names))
    for i, (n, e) in enumerate(zip(names, edge)):
        k = seen.get(n, 0) + 1; seen[n] = k
        dst = D / f'{i:03d}_{n}'
        if not dst.exists():
            subprocess.run([AR, 'xN', str(k), str(path), n], cwd=str(D), check=True); (D / n).rename(dst)
        member = dst.read_bytes(); r = {'i': i, 'miembro': n, 'ocurrencia': k, 'edge': e, 'sha_miembro': sha(member)}
        assert pathlib.PurePosixPath(e).name == n, (e, n)
        cmd = subprocess.run([NINJA, '-C', str(BP4), '-t', 'commands', '-s', e], capture_output=True, text=True).stdout.strip().splitlines()
        cmd = [c for c in cmd if ' -o ' in c or '/Fo' in c]
        if not cmd: r['estado'] = 'SIN_COMANDO'; res.append(r); continue
        c = cmd[-1]; newo = (CL / f'{i:03d}_{n}').as_posix()
        c2 = c.replace(' -o ' + e, ' -o ' + newo).replace(' -MD -MT ' + e, ' -MD -MT ' + newo)
        c2 = re.sub(r'-MF \S+', f'-MF {newo}.d', c2) if '-MF' in c2 else c2 + f' -MD -MF {newo}.d'
        r['comando'] = c2; t0 = time.time()
        p = subprocess.run(c2, cwd=str(BP4), shell=True, capture_output=True, text=True, errors='replace'); r['s'] = round(time.time() - t0, 1)
        if p.returncode or not pathlib.Path(newo).exists(): r['estado'] = 'FALLO'; r['error'] = (p.stdout + p.stderr)[-400:]
        else:
            nb = pathlib.Path(newo).read_bytes(); r['sha_limpio'] = sha(nb); r['estado'] = 'EQUIVALENTE' if coff_eq(member, nb) else f'DISTINTO ({len(member)}/{len(nb)} B)'
        res.append(r); print(lib, i, n, r['estado'], r.get('s'), r.get('error', '')[-150:]); sys.stdout.flush()
    out[lib] = res
json.dump(out, open(LAB / 'libs_reconstruccion.json', 'w', encoding='utf-8'), indent=1)
for lib, res in out.items(): print(lib, sum(r['estado'] == 'EQUIVALENTE' for r in res), '/', len(res))
