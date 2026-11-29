"""GENESIS-II H3: separa una captura VU0 LOCAL (PS2_VU0_RECORD) en registros por imagen para 'vurecomp --vu0-exact', como los registros
historicos que alimentaron cada etapa (phase4/phase20: solo 7A849 con sus 4 entradas; phase48/phase49: solo 485CC con entradas 0/592/3120).
Filtra coverage.tsv / pc-hits.tsv y copia la imagen y las semillas de las entradas elegidas. No altera ningun dato.
Uso: separar_vu0.py <captura_vu0> <destino> <CLAVE> <entrada_hex>[,<entrada_hex>...]"""
import sys, shutil, pathlib
src, dst, key, ents = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3], set(sys.argv[4].split(','))
dst.mkdir(parents=True, exist_ok=False); shutil.copyfile(src / f'{key}.bin', dst / f'{key}.bin')
for p in src.glob(f'{key}_*.seed'):
    if p.name.split('_')[1] in ents: shutil.copyfile(p, dst / p.name)
for name in ('coverage.tsv', 'pc-hits.tsv'):
    rows = (src / name).read_text().splitlines(); keep = [r for r in rows[1:] if r.split()[0] == key and r.split()[1] in ents] if name == 'coverage.tsv' else [r for r in rows if r.split()[0] == key and r.split()[1] in ents]
    (dst / name).write_text('\n'.join(([rows[0]] if name == 'coverage.tsv' else []) + keep) + '\n')
print(dst, sorted(p.name for p in dst.iterdir()))
