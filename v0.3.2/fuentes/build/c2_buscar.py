"""CIERRE F2 - localiza, para cada entrada del enlace del motor cand9 (= cand7 C7/link.cmd), los scripts que la mencionan (productor)."""
import json, os, pathlib, re
ROOT = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro'); O = ROOT / 'outputs'
BS = chr(92)
lk = (O / 'filo_suave_f4/build/C7/link.cmd').read_text()
ins = [t.strip('"') for t in re.findall(r'"[^"]+"|\S+', lk)]
rsp = (O / 'technical_preview_2_rc2/build/units.rsp').read_text()
units = [t.strip('"') for t in re.findall(r'"[^"]+"|\S+', rsp)]
targets = [t for t in ins if t.lower().endswith(('.obj', '.lib', '.res')) and not t.startswith('/') and 'implib' not in t] + units
norm = lambda p: p.replace(BS, '/').lower()
names = {}
for t in targets: names.setdefault(pathlib.Path(norm(t)).name, []).append(norm(t))
hits = {norm(t): [] for t in targets}
EXT = ('.cmd', '.rsp', '.ninja', '.bat', '.ps1', '.json', '.py', '.txt')
for base in (O, ROOT / 'work'):
    for dp, dn, fn in os.walk(base):
        dn[:] = [d for d in dn if d not in ('runs', '.git', 'PrivateGameLogs', 'GameLogs')]
        for f in fn:
            if not f.lower().endswith(EXT) and f != 'build.ninja': continue
            p = pathlib.Path(dp) / f
            try:
                if p.stat().st_size > 8_000_000: continue
                s = norm(p.read_text(errors='ignore'))
            except Exception: continue
            for k, lst in names.items():
                if k in s:
                    for full in lst:
                        if full in s: hits[full].append(str(p))
json.dump({'enlace': str(O / 'filo_suave_f4/build/C7/link.cmd'), 'entradas': targets, 'referencias': hits}, open('inventario_referencias.json', 'w', encoding='utf-8'), indent=1)
for t in targets:
    h = [x for x in hits[norm(t)] if not x.lower().endswith(('link.cmd', 'units.rsp', 'inventario_referencias.json'))]
    print(pathlib.Path(t).name, len(h), [pathlib.Path(x).relative_to(ROOT).as_posix() for x in h[:3]])
