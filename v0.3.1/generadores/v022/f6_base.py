"""F6 (Claude 2) - control A: relink the published v0.2.1 engine (bc655b46) from the cierre_f3 reconstructed objects
(read-only) + the v0.2.1 GPU unit (fx5_adaptativo_f1/build/gpu_fx5l.obj). Output in work/f6/base. Equivalence is checked
after normalizing TimeDateStamp/CheckSum/debug directory, as in cierre_f3/c3_enlazar.py."""
import hashlib, json, pathlib, struct, subprocess, sys
O = pathlib.Path(r'%USERPROFILE%\Documents\Codex\2026-11-05\operaci-n-pu-o-de-hierro\outputs')
F6 = pathlib.Path(__file__).resolve().parent; B = F6 / 'base'
sha = lambda p: hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
PUB = O / 'cierre_v021/paquete/TekkenTagNativeRecomp-v0.2.1-win64/bin/TekkenTag.exe'
assert sha(PUB).startswith('bc655b46')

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

def base_link_cmd(out_dir):
    """cierre_f3 relink recipe (v0.2.0) with gpu_aa7 -> gpu_fx5l (= v0.2.1) and outputs redirected to out_dir."""
    E = O / 'cierre_f3/enlace'; lk = (E / 'link.cmd').read_text()
    old = str(O / 'cierre_f2/rebuild/gpu_aa7.obj'); assert lk.count(old) == 1
    lk = lk.replace(old, str(O / 'fx5_adaptativo_f1/build/gpu_fx5l.obj'))
    for n in ('TekkenTag.exe', 'ps2run.map', 'ps2run.lib', 'ps2run.pdb'):
        assert lk.count(str(E / n)) == 1, n; lk = lk.replace(str(E / n), str(out_dir / n))
    return lk

if __name__ == '__main__':
    B.mkdir(parents=True, exist_ok=True); lk = base_link_cmd(B); (B / 'link.cmd').write_text(lk)
    p = subprocess.run(['cmd', '/c', str(B / 'link.cmd')], capture_output=True, text=True, errors='replace'); (B / 'link.log').write_text(p.stdout + p.stderr)
    exe = B / 'TekkenTag.exe'; assert p.returncode == 0 and exe.exists(), (p.stdout + p.stderr)[-2000:]
    a, b = PUB.read_bytes(), exe.read_bytes()
    r = {'published': sha(PUB), 'relinked': sha(exe), 'sizes': [len(a), len(b)], 'equivalent_normalized': len(a) == len(b) and norm(a) == norm(b)}
    (B / 'result.json').write_text(json.dumps(r, indent=1)); print(r)
