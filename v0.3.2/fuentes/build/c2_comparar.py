"""CIERRE F2 - compara objetos COFF limpios frente a los de cand9 ignorando solo TimeDateStamp (bytes 4-7 de la cabecera COFF), y
lista las posiciones de cualquier otra diferencia."""
import json, pathlib
O = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\outputs'); LAB = O / 'cierre_f2'
res = json.load(open(LAB / 'recompilacion.json', encoding='utf-8')); out = []
for r in res:
    if 'sha_limpio' not in r: out.append({'objeto': r['objeto'], 'estado': r['estado']}); continue
    a = (O / r['objeto']).read_bytes(); b = (LAB / 'rebuild' / pathlib.Path(r['objeto']).name).read_bytes()
    if a[:2] in (b'\x00\x00',) and a[2:4] == b'\xff\xff':   # bigobj: TimeDateStamp en offset 8
        ts = range(8, 12)
    else: ts = range(4, 8)
    diff = [i for i in range(min(len(a), len(b))) if a[i] != b[i] and i not in ts]
    e = 'EQUIVALENTE (solo marca de tiempo COFF)' if len(a) == len(b) and not diff else f'DISTINTO: {len(diff)} bytes, tamanos {len(a)}/{len(b)}, primeros {diff[:5]}'
    out.append({'objeto': r['objeto'], 'estado': e}); print(pathlib.Path(r['objeto']).name, e)
json.dump(out, open(LAB / 'comparacion_objetos.json', 'w', encoding='utf-8'), indent=1)
