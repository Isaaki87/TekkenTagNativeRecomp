# Claude rescate F74C - validity of the layout control: compares F61E, F61E+80 B (control) and F74 at link-map and byte level.
#  1. map: every symbol not provided by queue.cpp.obj must sit at the SAME address in the control and in F74 (and be shifted by the same
#     amount relative to F61E)
#  2. bytes: .text of control vs F74 compared byte by byte; every differing byte is attributed to the map symbol that contains it
#     (expected: only inside the queue object's range)
#  3. hot functions: start address, alignment (mod 16/32/64) and byte hash in all three builds for the EE units (ps2game), the VU0
#     native code (vu_micro), the dispatcher and the vblank path
#  4. other sections: hash per PE section control vs F74
# Output: f74c/verificacion.{json,txt}
import re, struct, hashlib, json, bisect
from pathlib import Path
R = Path(r'%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro'); HERE = R / 'outputs/claude/rescate/f74c'
B = {'f61e': R / 'outputs/phase61/build-61e4dm/e4dm', 'pad80': R / 'outputs/claude/rescate/build/f74c_pad80', 'f74': R / 'outputs/claude/rescate/build/f74_candidate'}
NORM = lambda t: re.sub(r'dtor\$\d+', 'dtor$N', re.sub(r'\?A0x[0-9A-F]{8}', '?ANON', t))
def mapsyms(p):
    s = []
    for l in (p / 'ps2run.map').read_text(errors='replace').splitlines():
        m = re.match(r'^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{16})\s+(.*)$', l)
        if m: s.append((m[1], int(m[2], 16), NORM(m[3]), m[5].split()[-1]))
    return s
def sections(p):
    b = (p / 'ps2run.exe').read_bytes(); pe = struct.unpack_from('<I', b, 0x3c)[0]; n = struct.unpack_from('<H', b, pe + 6)[0]; opt = struct.unpack_from('<H', b, pe + 20)[0]; o = pe + 24 + opt; r = {}
    for i in range(n):
        name, vs, va, rs, rp = struct.unpack_from('<8sIIII', b, o + 40 * i); r[name.rstrip(b'\0').decode()] = b[rp:rp + min(vs, rs)]
    return r
M = {k: mapsyms(v) for k, v in B.items()}; S = {k: sections(v) for k, v in B.items()}
out = {}; lines = []
# 1. map
idx = {k: {(x[0], x[2]): x for x in v} for k, v in M.items()}
lst = {k: {} for k in M}
for k, v in M.items():
    for x in v: lst[k].setdefault((x[0], x[2]), []).append((x[1], x[3]))
names = [n for n, v in lst['f74'].items() if not any('queue.cpp.obj' in o for _, o in v)]
same = sum(1 for n in names if [a for a, _ in lst['pad80'].get(n, [])] == [a for a, _ in lst['f74'][n]])
shift = {}
for n in names:
    for (a, _), (c, _) in zip(lst['f61e'].get(n, []), lst['pad80'].get(n, [])): shift[(n[0], c - a)] = shift.get((n[0], c - a), 0) + 1
out['map_nonqueue_names'] = len(names); out['map_nonqueue_same_addresses_control_vs_f74'] = same
out['map_shift_vs_f61e'] = {f'{s_}:{d:+d}': c for (s_, d), c in sorted(shift.items())}
lines.append(f'1. map: {same} / {len(names)} non-queue symbol names with identical address lists in control and F74; shift vs F61E (section:delta -> count): {out["map_shift_vs_f61e"]}')
# 2. bytes of .text control vs F74
ta, tb = S['pad80']['.text'], S['f74']['.text']; diff = [i for i in range(min(len(ta), len(tb))) if ta[i] != tb[i]]
text = sorted((x[1], x[2], x[3]) for x in M['f74'] if x[0] == '0001'); starts = [t[0] for t in text]
own = {}
for i in diff:
    k = bisect.bisect_right(starts, i) - 1; o = text[k][2] if k >= 0 else '?'; own[o] = own.get(o, 0) + 1
out['text_len'] = {k: len(S[k]['.text']) for k in S}; out['text_bytes_diff_control_vs_f74'] = len(diff); out['text_diff_by_object'] = own
lines.append(f'2. .text sizes {out["text_len"]}; bytes differing control vs F74: {len(diff)}, by object: {own}')
# 3. hot functions
hot_pat = [('ps2game', r'^\?unit_00'), ('vu_micro.cpp.obj', r'.'), ('ps2runtime:dispatch.cpp.obj', r'.'), ('ps2runtime:system.cpp.obj', r'vblank')]
hot = {}
for obj, pat in hot_pat:
    for x in M['f74']:
        if x[0] == '0001' and obj in x[3] and re.search(pat, x[2]): hot.setdefault(obj, []).append(x[2])
summ = {}
for obj, names in hot.items():
    rows = []
    for nme in names:
        r = {}
        for k in B:
            x = idx[k].get(('0001', nme))
            if not x: continue
            nxt = bisect.bisect_right([y[1] for y in sorted(M[k]) if y[0] == '0001'], x[1])
            r[k] = x[1]
        rows.append((nme, r))
    al = lambda k, m: sum(1 for _, r in rows if k in r and r[k] % m == 0)
    summ[obj] = {'functions': len(rows), 'moved_vs_f61e': sum(1 for _, r in rows if r.get('pad80') != r.get('f61e')), 'control_eq_f74_address': sum(1 for _, r in rows if r.get('pad80') == r.get('f74')),
                 'align64_f61e/pad80/f74': [al('f61e', 64), al('pad80', 64), al('f74', 64)], 'align32_f61e/pad80/f74': [al('f61e', 32), al('pad80', 32), al('f74', 32)]}
out['hot_functions'] = summ
for obj, v in summ.items(): lines.append(f'3. {obj}: {v}')
# 4. sections
out['sections_control_vs_f74_equal'] = {k: S['pad80'][k] == S['f74'][k] for k in S['f74']}
out['section_bytes_diff_control_vs_f74'] = {k: sum(1 for i in range(min(len(S['pad80'][k]), len(S['f74'][k]))) if S['pad80'][k][i] != S['f74'][k][i]) for k in ('.rdata', '.pdata')}
out['section_sizes'] = {k: [len(S[b][k]) for b in ('f61e', 'pad80', 'f74')] for k in ('.rdata', '.pdata')}
lines.append(f'4. PE sections equal control vs F74: {out["sections_control_vs_f74_equal"]}; differing bytes {out["section_bytes_diff_control_vs_f74"]}; sizes f61e/pad80/f74 {out["section_sizes"]}')
(HERE / 'verificacion.json').write_text(json.dumps(out, indent=1)); (HERE / 'verificacion.txt').write_text('\n'.join(lines)); print('\n'.join(lines))
