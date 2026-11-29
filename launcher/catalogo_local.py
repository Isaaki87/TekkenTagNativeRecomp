"""Genera launcher/src/engines.json con los SHA-256 de un motor COMPILADO LOCALMENTE (bin/ con el motor renombrado y sus 6 DLL),
para que el launcher acepte ese motor. El catalogo distribuido en v0.1.0 fija el motor oficial; un motor propio produce otros hashes.
Uso: python -I -B catalogo_local.py <carpeta_bin>"""
# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib, json, pathlib, sys
bin_dir = pathlib.Path(sys.argv[1]); names = ['TekkenTagNativeRecompEngine.exe', 'SDL2.dll', 'wgpu_native.dll', 'msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll']
files = {n: hashlib.sha256((bin_dir / n).read_bytes()).hexdigest() for n in names}
out = pathlib.Path(__file__).resolve().parent / 'src/engines.json'
out.write_text(json.dumps([{'Id': 'f61e', 'Name': 'Tekken Tag Native Recomp', 'Hint': 'bin', 'Notes': 'local build', 'Experimental': False, 'Horplus': True, 'Files': files}], indent=2), encoding='utf-8')
print('engines.json escrito:', out)
