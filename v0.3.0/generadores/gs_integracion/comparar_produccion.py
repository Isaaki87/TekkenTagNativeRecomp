"""GS VIII integracion — compara ex2p (fuente de produccion gpu_fx5.cpp) con la politica B certificada (gs_certificacion/evidencia/e4v2, modo natural)
y con el juego (x1: SHA de VRAM por vblank y VRAM final). Exige igualdad exacta en todas las fronteras, imagenes y VRAM final. -> evidencia/produccion_resumen.json"""
import json, pathlib
LAB = pathlib.Path(__file__).resolve().parent; E4 = LAB.parent / 'gs_certificacion/evidencia/e4v2'
def key(d): return ([(x['tipo'], x['registro'], x['sha_vram'], x['clut'], x['fb'], x['z']) for x in d['vblanks']], [(x['registro'], x['imagen'], x['wh']) for x in d['imagenes']], d['final']['sha_vram'])
res = {}; ok = True
for f in sorted((LAB / 'evidencia/produccion').glob('v_*_P.json')):
    sc, s = f.stem.split('_')[1], f.stem.split('_')[2]
    p = json.loads(f.read_text(encoding='utf-8')); b = json.loads((E4 / f'v_{sc}_{s}_B.json').read_text(encoding='utf-8'))
    igual_b = key(p) == key(b)
    juego = (p['vblanks_iguales'] == 10 and p['final']['igual_juego']) if s == 'x1' else None
    res[f'{sc} {s}'] = {'igual_a_B_certificada': igual_b, 'igual_al_juego_x1': juego, 'fronteras': len(p['vblanks']), 'imagenes': len(p['imagenes'])}
    ok = ok and igual_b and juego is not False
out = {'combinaciones': res, 'n': len(res), 'PASA': ok and len(res) == 18}
(LAB / 'evidencia/produccion_resumen.json').write_text(json.dumps(out, indent=1), encoding='utf-8')
for k, v in res.items(): print(k, v)
print('PRODUCCION FX5', 'PASA' if out['PASA'] else 'FALLA')
