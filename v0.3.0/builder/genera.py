# SPDX-License-Identifier: GPL-3.0-or-later
"""Tekken Tag Tournament Native Recomp: builds the game-derived part of the engine on the user's own computer, from the user's own disc image.
Nothing derived from the game is shipped: this program reads the disc image (read only), translates it, compiles it and verifies the result.
Usage: genera.py --iso <image.iso> --work <new folder> --engine avx2|sse41 --out <engine.exe>
Progress is written to stdout as 'PROGRESS <percent> <step>'. TTNR_BUILD_JOBS limits the number of simultaneous compilations."""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); sys.dont_write_bytecode = True
import hashlib, json, os, re, struct, subprocess, shutil
H = pathlib.Path(__file__).resolve().parent
ELF_SHA = '8057ac6ffcdbe86f1956804797be85fca808811bf9ceb5e9e8dac1e4b05f889a'
class Fallo(Exception): pass
def sha(b): return hashlib.sha256(b).hexdigest()
def lf(p): return p.read_bytes().replace(b'\r\n', b'\n').decode('utf-8')
def corre(args, donde, etapa):
    r = subprocess.run([str(x) for x in args], cwd=str(donde), capture_output=True, text=True, errors='replace', creationflags=0x08000000 if os.name == 'nt' else 0)
    if r.returncode: raise Fallo(f'{etapa}: exit {r.returncode}\n{(r.stdout + r.stderr)[-1500:]}')
    return r.stdout
def lee_elf(iso):
    """The game's executable out of an ISO 9660 image, by name; the image is only read."""
    with open(iso, 'rb') as f:
        def sec(n, c=1): f.seek(n * 2048); return f.read(c * 2048)
        p = sec(16)
        if p[:6] != b'\x01CD001': raise Fallo('ISO: not an ISO 9660 image')
        lba, = struct.unpack_from('<I', p, 158); tam, = struct.unpack_from('<I', p, 166); d = sec(lba, (tam + 2047) // 2048); o = 0
        while o < tam:
            n = d[o]
            if not n: o = (o // 2048 + 1) * 2048; continue
            if d[o + 33:o + 33 + d[o + 32]].split(b';')[0].upper() == b'SLUS_200.01':
                f.seek(struct.unpack_from('<I', d, o + 2)[0] * 2048); e = f.read(struct.unpack_from('<I', d, o + 10)[0])
                if sha(e) != ELF_SHA: raise Fallo('ISO: this is not the supported disc version (SLUS-20001)')
                return e
            o += n
    raise Fallo('ISO: SLUS_200.01 not found (Tekken Tag Tournament NTSC-U is required)')
def ee(elf, w):
    (w / 'juego.elf').write_bytes(elf); (w / 'entradas.txt').write_text('34a184\n')
    corre([H / 'bin/eerecomp.exe', 'juego.elf', '--entries', 'entradas.txt', '--out', 'ee'], w, 'EE')
    R = json.loads((H / 'ee/recetas.json').read_text(encoding='utf-8'))['unidades']
    if sorted(R) != sorted(p.name for p in (w / 'ee').iterdir()): raise Fallo('EE: unexpected set of units')
    for n, u in R.items():
        t = lf(w / 'ee' / n)
        if sha(t.encode()) != u['generado']: raise Fallo('EE: unexpected translation of ' + n)
        l = t.split('\n')
        for i, x in reversed(u.get('insertar', [])): l[i:i] = x
        t = '\n'.join(l)
        if sha(t.encode()) != u['final']: raise Fallo('EE: recipe mismatch in ' + n)
        (w / 'ee' / n).write_bytes(t.encode())
    ph, = struct.unpack_from('<I', elf, 28); n, = struct.unpack_from('<H', elf, 44)
    def pal(va, c):
        for i in range(n):
            t, off, v, _, fs = struct.unpack_from('<5I', elf, ph + 32 * i)
            if t == 1 and v <= va < v + fs: return ', '.join(f'0x{x:08X}u' for x in struct.unpack_from(f'<{c}I', elf, off + va - v))
        raise Fallo('EE: address outside the executable')
    t = lf(H / 'ee/e2_ff_398cf8.hpp.in').replace('@LOOP@', pal(0x398CE8, 14)).replace('@LEAF@', pal(0x35C678, 8)); (w / 'ee/e2_ff_398cf8.hpp').write_bytes(t.encode())
def imagenes(elf):
    """VU microprograms are uploaded with VIF MPG packets stored in the executable: 4 packets for VU0, 16 for VU1."""
    def carga(p, n, tam):
        m = bytearray(tam)
        for _ in range(n):
            while True:
                v, = struct.unpack_from('<I', elf, p); p += 4
                if v >> 24 & 0x7f == 0x4a: break
            c = ((v >> 16 & 255) or 256) * 8; a = (v & 0xffff) * 8; m[a:a + c] = elf[p:p + c]; p += c
        return m
    a = carga(0x1b6f34, 4, 4096); b = bytearray(a); b[0x250:0x488] = a[0:0x238]; b[0x750:0x770] = a[0x218:0x238]; c = carga(0x1b8a34, 16, 16384)
    for m, s in ((a, '039e70986ae90207f654e3ba1084191f716e297e39fce7661fadb6ad41bf8326'), (b, '3087d52fb72fdb069328d426cc47bc9de168e33ae4f337a0d52c043cdf741ee9'), (c, 'bfa6c038820815fccf4256386d2d1b545a967a285bd1b2ff4a1ed88c8062157b')):
        if sha(m) != s: raise Fallo('VU: unexpected microprogram image')
    return a, b, c
BASE = ('34879A8AC543ECA6_2AD0', '73EA8BBC782DC3F4_1D10', '819E2A276A24283A_0190', '98C7DF5B6B6D6D3C_0280', 'A2ABDB5D0F30DEC2_1900', 'A92B4BD28556B03A_0020', 'F2C69F04EBB78E77_2B20')
EXTRA = ('11C4016D7C80A620_3200', '7448A6159EEC227D_3B98', '7AF56A62D6A66582_3840', 'A0FC7A2135476C8A_15E0')
P61 = ('11C4016D7C80A620', '7448A6159EEC227D', '7AF56A62D6A66582', '7CF133AA396F7430', 'A0FC7A2135476C8A', 'DB2D121A42EAF5AD')
def vu1(img, w):
    for d, l in (('r1', BASE), ('r2', EXTRA)):
        (w / d).mkdir(); [(w / d / (n + '.bin')).write_bytes(img) for n in l]
        corre([H / 'bin/vurecomp.exe', d, 'v' + d[1]], w, 'VU1')
    (w / 'vu').mkdir()
    for n in ('vu1_000', 'vu1_001', 'vu1_table'): (w / 'vu' / (n + '.cpp')).write_bytes(lf(w / 'v1' / (n + '.cpp')).encode())
    c = {}
    for p in sorted((w / 'v2').glob('vu1_0*.cpp')):
        for m in re.finditer(r'^void vu1_([0-9A-F]{16})\(.*?^}\n', lf(p), re.M | re.S): c[m[1]] = m[0]
    t = '#include "ps2/vu_ops.hpp"\n\nnamespace gen61 {\n\nusing namespace ps2;\nusing namespace ps2::vuops;\n\n' + '\n'.join(c[k] for k in P61) + '\nconst ps2::vu::Program kVuProgramsP61[] = {\n' + ''.join(f'    {{0x{k}ull, vu1_{k}}},\n' for k in P61)
    (w / 'vu/p61_vu1_doblefilo.cpp').write_bytes((t + '};\n\n}\n\nvoid register_generated_vu_p61() { ps2::vu::register_programs(gen61::kVuProgramsP61, 6u); }\n').encode())
def vu0(a, b, w):
    import vu0.etapas_finales as F
    shutil.copyfile(H / 'vu0/vu_micro.cpp', w / 'vu_micro.cpp')
    for k, img, es in (('7A849CC518A9087B', a, (0x250, 0, 0xC30, 0x750)), ('485CC1C0F513796D', b, (0x250, 0, 0xC30))):
        d = w / ('r0_' + k); d.mkdir(); (d / (k + '.bin')).write_bytes(img)
        (d / 'coverage.tsv').write_text('image entry calls instructions ns\n' + ''.join(f'{k} {e:04X} 1 1 {9 - i}\n' for i, e in enumerate(es)))
        corre([H / 'bin/vurecomp_exact.exe', '--vu0-exact', d.name, f'./vu0_{k}.inc', 'vu_micro.cpp', '0'], w, 'VU0')
    corre([sys.executable, '-I', H / 'vu0/genealogia_g2b.py', w / 'vu0_7A849CC518A9087B.inc', w / 'vu0_485CC1C0F513796D.inc', H / 'vu0/vu_micro.cpp', w / 'g2b'], w, 'VU0')
    p = F.avx2(lf(w / 'g2b/outputs/native592/src/pipeline_g2b.inc')); (w / 'vu/pipeline_vx2.inc').write_bytes(p.encode()); (w / 'vu/pipeline_vx2_sse41.inc').write_bytes(F.sse41(p).encode())
def fuentes(iso, w):
    e = lee_elf(iso); ee(e, w); a, b, c = imagenes(e); vu1(c, w); vu0(a, b, w)
COMUN = ['-nostdlibinc', '-D__MM_MALLOC_H', '-DPS2_GPU', '-O3', '-DNDEBUG', '-std=gnu++20', '-D_DLL', '-D_MT', '-w']
def arboles(w):
    """Header sets: some units use the variant arithmetic headers, and each processor level has its own vector header."""
    for n, capas in (('avx2', ('avx2',)), ('avx2a', ('alt', 'avx2')), ('sse41', ('sse41',)), ('sse41a', ('alt', 'sse41')), ('base', ()), ('vu0', ('vu0',))):
        d = w / 'inc' / n / 'ps2'; d.mkdir(parents=True)
        for p in (H / 'inc/base').iterdir(): shutil.copyfile(p, d / p.name)
        for c in capas:
            for p in ((H / 'inc' / c).iterdir() if c != 'vu0' else [H / 'inc/sse41/vu0_sse41.hpp']): shutil.copyfile(p, d / p.name)
def ordenes(w, isa):
    """(object name, source, arguments) for everything derived from the game in one engine."""
    alt = set(json.loads((H / 'ee/unidades_alt.json').read_text())); L = []; cab = ['-I' + str(H / 'cab')]
    nivel = ['-ffp-contract=off'] + (['-mavx2', '-mfma'] if isa == 'avx2' else ['-march=x86-64'])
    L.append(('vu_micro', H / 'vu0/vu0_local.cpp', cab + ['-I' + str(w / 'inc/vu0'), f'-DPS2_VU0_GENERATED="{(w / "vu/pipeline_vx2.inc").as_posix()}"', f'-DPS2_VU0_SSE41_GENERATED="{(w / "vu/pipeline_vx2_sse41.inc").as_posix()}"',
              '-fprofile-use=' + str(H / 'vu0/vu0.profdata'), '-DPS2_VU0_AVX2', '-ffp-contract=off', '-DP40_REVERSE4_SHUFFLE=1', '-DP40_DEAD_MAC=1', '-ffunction-sections', '-fdata-sections']))
    for p in sorted((w / 'ee').glob('unit_*.cpp')):
        L.append((p.stem, p, cab + ['-I' + str(w / 'inc' / (isa + ('a' if p.stem in alt else ''))), '-DPS2_EE_E2_FASTFORWARD=1'] + nivel))
    for p in (w / 'ee/table.cpp', w / 'vu/vu1_000.cpp', w / 'vu/vu1_001.cpp', w / 'vu/vu1_table.cpp', w / 'vu/p61_vu1_doblefilo.cpp'):
        L.append((p.stem, p, cab + ['-I' + str(w / 'inc/base'), '-I' + str(w / 'ee')]))
    return L
def compila(w, isa, clang, n, avisa=lambda i, t: None):
    from concurrent.futures import ThreadPoolExecutor, as_completed
    arboles(w); (w / 'obj').mkdir(); L = ordenes(w, isa); L.sort(key=lambda x: (x[0] != 'vu_micro', -x[1].stat().st_size))
    def uno(x): corre([clang, *COMUN, *x[2], '-c', x[1], '-o', w / 'obj' / (x[0] + '.obj')], w, 'compile ' + x[0])
    with ThreadPoolExecutor(n) as p:
        F = [p.submit(uno, x) for x in L]
        try:
            for i, f in enumerate(as_completed(F)): f.result(); avisa(i + 1, len(L))
        except BaseException:
            for f in F: f.cancel()
            raise
def rellena(w, hueco, manifiesto):
    """Places the compiled objects in the engine (addresses come from the manifest) and returns the finished executable."""
    import coff
    e = bytearray(hueco); m = json.loads(manifiesto)
    if sha(hueco) != m['hueco']: raise Fallo('engine: the shipped part is damaged')
    for n, (S, X) in m['objetos'].items(): coff.escribe(e, coff.Obj((w / 'obj' / (n + '.obj')).read_bytes()), S, X, m)
    if sha(e) != m['final']: raise Fallo('engine: the result does not match the certified engine')
    return bytes(e)
def avisa(n, t): print(f'PROGRESS {n} {t}', flush=True)
def principal(a):
    o = dict(zip(a[::2], a[1::2])); isa = o['--engine']; w = pathlib.Path(o['--work']).resolve(); out = pathlib.Path(o['--out']).resolve()
    n = int(os.environ.get('TTNR_BUILD_JOBS') or max(2, min(8, (os.cpu_count() or 4) // 2)))
    if isa not in ('avx2', 'sse41'): raise Fallo('unknown engine')
    w.mkdir(parents=True)
    try:
        avisa(1, 'translate'); fuentes(o['--iso'], w); avisa(18, 'compile')
        compila(w, isa, H / 'llvm/bin/clang.exe', n, lambda i, t: avisa(18 + 78 * i // t, 'compile'))
        avisa(97, 'verify'); e = rellena(w, (H / f'engine/{isa}.part').read_bytes(), (H / f'engine/{isa}.json').read_text(encoding='utf-8'))
        tmp = out.with_name(out.name + '.new'); tmp.write_bytes(e); os.replace(tmp, out); avisa(100, 'done')
    finally: shutil.rmtree(w, ignore_errors=True)
if __name__ == '__main__':
    try: principal(sys.argv[1:])
    except Fallo as x: print(x, file=sys.stderr); sys.exit(1)
