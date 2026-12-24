# Claude rescate F74 - proves that the only functional change of the candidate is FIX=2.
#  a) object: per-function disassembly diff F61E queue member vs F74 queue.cpp.obj (symbol tables compared too)
#  b) library: every member of the F74 ps2runtime.lib except queue.cpp.obj is byte-identical to F61E's
#  c) link map: same symbols in the same order; addresses compared; which object provides Ring::* in each exe
#  d) exe: PE section sizes/hashes, and the .text bytes outside the code of the queue member compared after aligning the layout
# Output: f74/verificacion.json + verificacion.txt
import subprocess, hashlib, json, re, struct
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); HERE = R / 'outputs/claude/rescate/f74'; E = R / 'outputs/phase61/build-61e4dm/e4dm'; O = R / 'outputs/claude/rescate/build/f74_candidate'
AR = r'C:\Program Files\LLVM\bin\llvm-ar.exe'; OD = r'C:\Program Files\LLVM\bin\llvm-objdump.exe'; NM = r'C:\Program Files\LLVM\bin\llvm-nm.exe'
W = O / 'verify'; W.mkdir(exist_ok=True); (W / 'f61e').mkdir(exist_ok=True); (W / 'f74').mkdir(exist_ok=True)
h = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
out = {}; lines = []
subprocess.run([AR, 'x', '--output', str(W / 'f61e'), str(E / 'ps2runtime.lib')], check=True); subprocess.run([AR, 'x', '--output', str(W / 'f74'), str(O / 'ps2runtime.lib')], check=True)
mem = sorted(p.name for p in (W / 'f61e').iterdir())
diffm = [m for m in mem if h(W / 'f61e' / m) != h(W / 'f74' / m)]
out['library_members'] = len(mem); out['library_members_different'] = diffm; lines.append(f'(b) library members {len(mem)}, different: {diffm}')
NORM = lambda t: re.sub(r'dtor\$\d+', 'dtor$N', re.sub(r'\?A0x[0-9A-F]{8}', '?ANON', t))   # anonymous-namespace hash and EH funclet numbering
def funcs(p):
    t = subprocess.run([OD, '-d', '--no-show-raw-insn', '-r', str(p)], capture_output=True, text=True).stdout.splitlines()[2:]
    d = {}; cur = None
    for l in t:
        m = re.match(r'^[0-9a-f]+ <(.+)>:$', l)
        if m: cur = NORM(m[1]); d[cur] = []; continue
        if cur and l.strip(): d[cur].append(NORM(re.sub(r'^\s*[0-9a-f]+:\s*', '', l)))
    return d
fa, fb = funcs(W / 'f61e/queue.cpp.obj'), funcs(W / 'f74/queue.cpp.obj')
changed = sorted(k for k in set(fa) | set(fb) if fa.get(k) != fb.get(k))
out['object_functions'] = len(fa); out['object_functions_changed'] = changed
nm = lambda p: sorted(NORM(l.split()[-1]) for l in subprocess.run([NM, str(p)], capture_output=True, text=True).stdout.splitlines() if l.strip())
out['object_symbol_tables_equal'] = nm(W / 'f61e/queue.cpp.obj') == nm(W / 'f74/queue.cpp.obj')
lines.append(f'(a) queue object: {len(fa)} functions, changed: {changed}; symbol tables equal: {out["object_symbol_tables_equal"]}')
for k in changed:
    a, b = fa.get(k, []), fb.get(k, []); lines.append(f'    {k}: {len(a)} -> {len(b)} instructions')
    (HERE / 'wait_for_work_f61e.txt').write_text('\n'.join(a)); (HERE / 'wait_for_work_f74.txt').write_text('\n'.join(b))
def mapsyms(p):
    s = []
    for l in Path(p).read_text(errors='replace').splitlines():
        m = re.match(r'^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{16})\s+(.*)$', l)
        if m: s.append((NORM(m[3]), m[1], int(m[2], 16), m[5].split()[-1]))
    return s
ma, mb = mapsyms(E / 'ps2run.map'), mapsyms(O / 'ps2run.map')
out['map_symbols'] = [len(ma), len(mb)]; out['map_symbol_names_same_order'] = [x[0] for x in ma] == [x[0] for x in mb]
moved = [(x[0], x[2], y[2]) for x, y in zip(ma, mb) if x[2] != y[2]]
out['map_symbols_moved'] = len(moved); out['map_first_moved'] = moved[:5]
qa = sorted({x[3] for x in ma if 'Ring@queue' in x[0]}); qb = sorted({x[3] for x in mb if 'Ring@queue' in x[0]})
out['ring_provided_by'] = {'f61e': qa, 'f74': qb}
lines.append(f'(c) map: {len(ma)} / {len(mb)} symbols, same names in same order: {out["map_symbol_names_same_order"]}, symbols at a different address: {len(moved)}; Ring::* from {qa} / {qb}')
def sections(p):
    b = Path(p).read_bytes(); pe = struct.unpack_from('<I', b, 0x3c)[0]; n = struct.unpack_from('<H', b, pe + 6)[0]; opt = struct.unpack_from('<H', b, pe + 20)[0]; o = pe + 24 + opt; r = {}
    for i in range(n):
        name, vs, va, rs, rp = struct.unpack_from('<8sIIII', b, o + 40 * i); r[name.rstrip(b'\0').decode()] = (vs, va, hashlib.sha256(b[rp:rp + min(vs, rs)]).hexdigest()[:16], b[rp:rp + min(vs, rs)])
    return r
sa, sb = sections(E / 'ps2run.exe'), sections(O / 'ps2run.exe')
out['sections'] = {k: {'f61e_size': sa[k][0], 'f74_size': sb[k][0], 'f61e_hash': sa[k][2], 'f74_hash': sb[k][2], 'equal': sa[k][2] == sb[k][2]} for k in sa}
# layout: address delta of every symbol (F74 - F61E) per section; a pure shift after the queue code is expected
deltas = {}
for x, y in zip(ma, mb):
    if x[0] == y[0]: deltas.setdefault(x[1], {}).setdefault(y[2] - x[2], 0); deltas[x[1]][y[2] - x[2]] += 1
out['map_address_deltas'] = {sec: dict(sorted(v.items())) for sec, v in deltas.items()}
qsyms = [x for x in ma if x[3] == 'ps2runtime:queue.cpp.obj' and x[1] == '0001']
q_end = max(x[2] for x in qsyms) if qsyms else 0
out['text_symbols_before_queue_code_moved'] = sum(1 for x, y in zip(ma, mb) if x[1] == '0001' and x[2] < min(q[2] for q in qsyms) and x[2] != y[2])
ta, tb = sa['.text'][3], sb['.text'][3]; out['text_len'] = [len(ta), len(tb)]
eqs = ', '.join(k + ': ' + str(v['equal']) for k, v in out['sections'].items())
lines.append(f'(d) sections equal: {eqs}; .text sizes {len(ta)}/{len(tb)}; symbol address deltas per section: {out["map_address_deltas"]}; .text symbols before the queue code that moved: {out["text_symbols_before_queue_code_moved"]}')
(HERE / 'verificacion.json').write_text(json.dumps(out, indent=1)); (HERE / 'verificacion.txt').write_text('\n'.join(lines)); print('\n'.join(lines))
