# Phase61E step 2 (VU tree branch experimental/phase61e-vu0, on top of 615b2ef = packed publications for 485CC): P40_DEAD_MAC for the
# character-select VU0 image 485CC1C0F513796D, with EXACTLY the phase42 algorithm (outputs/phase42/scripts/transform42.py) and the
# phase17B CFG/publication model (outputs/phase17b/analysis/inventory.py), applied to the 485CC functions:
#   CFG      : per native function copy, states (pc, stop) from the generated goto targets of each label (both branch directions), the E-bit
#              delay modelled as in phase17B (successor carries stop = upper bit 30)
#   pubs     : MAC publications decoded from the upper word exactly as phase17B pubs(n,'MAC'); FSSET (lower 0x15) must not be reachable
#   readers  : lower FMEQ/FMAND/FMOR (0x18/0x1A/0x1B); STATUS readers / FSSET (0x14-0x17) must not be reachable
#   liveness : transform42 selection (newest publication with age >= 4 on every backward path) -> LIVE; every unreachable label LIVE
# VALIDATION FIRST: the same CFG/pub builder is run on the 7A849 functions of this file and must reproduce phase17B's CFG-publications.json
# (states and MAC publications) for all four entries; and transform42's liveness recomputed here must give the live sets phase42 used
# (recorded in outputs/phase42/static/transform42.json). Only then are the 485CC lines rewritten with the same macros as 7A849.
import json, re, sys, collections, hashlib
from pathlib import Path
R = Path(r'@TTNR_SANDBOX@'); F = R / 'work/tekken-phase40-vu0diag/diagnostic/phase40-vu0/pipeline.inc'
raw = F.read_bytes().decode(); crlf = '\r\n' in raw; lines = raw.replace('\r\n', '\n').split('\n')
def functions(key):
    fs = {}; cur = None
    for i, l in enumerate(lines):
        m = re.match(r'static VU0_NATIVE_TARGET Vu0Metrics vu0_native_%s_(\d+)\(\)\{' % key, l)
        if m: cur = int(m[1]); fs[cur] = {'start': i, 'nodes': {}}; continue
        if cur is None: continue
        if l.startswith('static ') or l.startswith('// phase50') or l.startswith('__attribute__'): cur = None; continue
        m = re.match(r'L_(\d+):\{', l)
        if m:
            pc = int(m[1]); hi = int(re.search(r'upper_aot\(r,(\d+)u', l)[1]); lm = re.search(r'lower_aot\(u,(\d+)u', l); lo = int(lm[1]) if lm else None
            fs[cur]['nodes'][pc] = {'pc': pc, 'line': i, 'hi': hi, 'lo': lo, 'major': lo >> 25 if lo is not None else None, 'tail': []}; last = pc
        elif fs[cur]['nodes']: fs[cur]['nodes'][last]['tail'].append(l)
    return fs
def mac_pubs(n):   # phase17B inventory.pubs(n,'MAC')
    h = n['hi']; f = h & 63; fd = h >> 6 & 31; idx = fd * 4 + (f & 3)
    L = [0x1e, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x2c, 0x2d, 0x2e]
    flag = (f < 0x3c and (f <= 0xf or 0x18 <= f <= 0x1c or f in L)) or (f >= 0x3c and (idx <= 0xf or 0x18 <= idx <= 0x1c or idx in L))
    out = [{'pc': n['pc'], 'kind': 'upper', 'backdate': 0}] if flag else []
    if n['major'] == 0x15: out.append({'pc': n['pc'], 'kind': 'FSSET', 'backdate': 4})
    return out
def graph(entry, nodes):   # phase17B inventory CFG
    succ = {}; seen = set(); q = collections.deque([(entry, False)])
    while q:
        key = q.popleft()
        if key in seen: continue
        seen.add(key); pc, stop = key; n = nodes[pc]; out = []
        if not stop:
            for t in dict.fromkeys(map(int, re.findall(r'goto L_(\d+);', '\n'.join(n['tail'])))):
                assert t in nodes; out.append((t, bool(n['hi'] & 0x40000000)))
        succ[key] = out; q.extend(out)
    return {'entry': entry, 'reachable_pcs': len({x[0] for x in seen}), 'reachable_states': len(seen),
            'states': [{'pc': pc, 'stop': stop, 'successors': [list(x) for x in succ[(pc, stop)]]} for pc, stop in sorted(seen)],
            'pubs': {str(pc): {'MAC': mac_pubs(n)} for pc, n in nodes.items()}}
def liveness(e, nodes, g):   # transform42 selection, verbatim logic
    st = {s['pc']: s for s in g['states']}; reach = set(st)
    pubs = {int(k) for k, x in g['pubs'].items() if x['MAC']}
    assert all(x['backdate'] == 0 for v in g['pubs'].values() for x in v['MAC']), 'FSSET publication reachable'
    low = {pc: n['major'] for pc, n in nodes.items()}
    bad = sorted(pc for pc in reach if low[pc] in (0x14, 0x15, 0x16, 0x17)); assert not bad, ('STATUS reader / FSSET reachable', e, bad)
    readers = sorted(pc for pc in reach if low[pc] in (0x18, 0x1A, 0x1B))
    pred = {p: [] for p in reach}
    for p, s in st.items():
        for q, _ in s['successors']:
            if q in pred: pred[q].append(p)
    entry = int(e); live = set(); sel = {}
    for rd in readers:
        found, initial, seen, work = set(), False, set(), [(p, 1) for p in pred[rd]]
        if rd == entry: initial = True
        while work:
            p, d = work.pop(); key = (p, min(d, 4))
            if key in seen: continue
            seen.add(key)
            if p in pubs and d >= 4: found.add(p); continue
            if p == entry: initial = True
            work += [(q, d + 1) for q in pred[p]]
        sel[rd] = {'producers': sorted(found), 'initial_slots_possible': initial}; live |= found
    return reach, pubs, readers, sel, live
# ---- validation on 7A849 ----
cfg17 = json.loads((R / 'outputs/phase17b/evidence/CFG-publications.json').read_text()); t42 = json.loads((R / 'outputs/phase42/static/transform42.json').read_text())
f7 = functions('7A849CC518A9087B'); assert sorted(f7) == [0, 592, 1872, 3120]
for e, fn in f7.items():
    assert len(fn['nodes']) == 512
    g = graph(e, fn['nodes']); ref = cfg17[str(e)]
    assert [(s['pc'], s['stop'], [tuple(x) for x in s['successors']]) for s in g['states']] == [(s['pc'], s['stop'], [tuple(x) for x in s['successors']]) for s in ref['states']], ('CFG differs from phase17B', e)
    assert {k: v['MAC'] for k, v in g['pubs'].items()} == {k: v['MAC'] for k, v in ref['pubs'].items()}, ('MAC pubs differ from phase17B', e)
    reach, pubs, readers, sel, live = liveness(e, fn['nodes'], g)
    assert sorted(live) == t42['functions'][str(e)]['live_reachable'], ('live set differs from phase42', e)
print('validation: 7A849 CFG, MAC publications and live sets reproduce phase17B / phase42 exactly for entries', sorted(f7))
# ---- 485CC ----
f4 = functions('485CC1C0F513796D'); assert sorted(f4) == [0, 592, 3120]
COMMIT = 'commit_packed(r,out);if(out.target>=0&&out.flags)pipe.set_mac(r.mac,r.status);'
STOP = 'if(stop){pipe.flush_q(r);'; WD = 'if(steps==1000000u){std::fprintf(stderr,"[vu0] program did not end\\n");'
report = {'source_sha256_before': hashlib.sha256(raw.encode()).hexdigest(), 'functions': {}}
for e, fn in f4.items():
    nodes = fn['nodes']; assert len(nodes) == 512
    g = graph(e, nodes); reach, pubs, readers, sel, live = liveness(e, nodes, g)
    unreach = set(nodes) - reach; live_labels = live | unreach; dead = sorted(p for p in reach if p not in live)
    for pc, n in nodes.items():
        i = n['line']; l = lines[i]
        assert l.count(COMMIT) == 1 and l.count(STOP) == 1 and l.count(WD) == 1, (e, pc)
        kind = 'LIVE' if pc in live_labels else 'DEAD'; pub = 1 if pc in pubs else 0
        l = l.replace(COMMIT, f'P40_COMMIT_{kind}(r,out);P40_CHECK_PUB(out,{pub},{pc}u);if(out.target>=0&&out.flags)P40_SETMAC_{kind}(pipe,r,out);')
        l = l.replace(STOP, 'if(stop){P40_EXIT(r);pipe.flush_q(r);').replace(WD, 'if(steps==P40_WD_LIMIT){P40_EXIT(r);std::fprintf(stderr,"[vu0] program did not end\\n");')
        if n['major'] in (0x18, 0x1A, 0x1B): l = l.replace('lower_aot(u,', f'P40_CHECK_READ({pc}u);lower_aot(u,', 1)
        lines[i] = l
    h = lines[fn['start']]; assert h.count('u.pipe=&pipe;') == 1; lines[fn['start']] = h.replace('u.pipe=&pipe;', 'u.pipe=&pipe;P40_DECL(r);', 1)
    report['functions'][str(e)] = {'reachable': len(reach), 'mac_publications_reachable': len(pubs & reach), 'readers': readers, 'selection': {str(k): v for k, v in sel.items()},
                                   'live_reachable': sorted(live), 'unreachable_treated_live': len(unreach), 'dead_reachable': len(dead),
                                   'dead_fraction_of_reachable_publications': len(set(dead) & pubs) / max(1, len(pubs & reach))}
    print('485CC entry', e, {k: v for k, v in report['functions'][str(e)].items() if k not in ('live_reachable', 'selection')})
new = '\n'.join(lines); report['source_sha256_after'] = hashlib.sha256(new.encode()).hexdigest()
(R / 'outputs/phase61/static').mkdir(parents=True, exist_ok=True); (R / 'outputs/phase61/static/transform61f.json').write_text(json.dumps(report, indent=1))
if '--dry' not in sys.argv: F.write_bytes((new.replace('\n', '\r\n') if crlf else new).encode()); print('written')
