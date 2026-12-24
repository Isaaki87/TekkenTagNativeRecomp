# Phase42: deterministic source transformation of the phase40 VU0 pipeline copy for P40_DEAD_MAC (compile-time OFF by default).
# Input: work/tekken-phase40-vu0diag at ad81576 (R4 already present behind P40_REVERSE4_SHUFFLE). Same file path is kept (codegen is
# path dependent). Only the four vu0_native_7A849CC518A9087B_* functions are touched, plus a P40_WD_LIMIT macro for the watchdog
# literal (default = the original 1000000) so a test build can exercise the watchdog path.
#
# Static analysis (per function copy, from the phase17B CFG evidence, all paths, both branch directions):
#   reader      = label whose lower op is FMEQ/FMAND/FMOR (0x18/0x1A/0x1B). STATUS readers / FSSET (0x14-0x17) must not exist.
#   selection   = FlagPipe::mac_slot picks the newest publication with age >= 4 (t advances by exactly 1 per label; the reader's own
#                 upper is published after its lower). Walking backwards from each reader, on every path the first publication at
#                 distance >= 4 is the selected producer -> LIVE. Publications at distance < 4 are rejected by age whatever their
#                 value, and older ones are never inspected, so omitting non-selected publications cannot change the selection.
#   LIVE        = selected producers + every label outside the CFG-reachable set of that copy (conservative). All others DEAD.
# DEAD labels: VF/ACC write unchanged, MAC/STATUS deferred into a lazy record (exact sticky OR of every publication + last value),
#              no FlagPipe publication. LIVE labels: apply the lazy record, then the original commit_packed and set_mac.
# Every exit (end of program and watchdog) applies the lazy record first, so r.mac / r.status are exact at every exit.
# Control-flow statements (if / && / goto / return) of the hot functions are NOT changed (PGO function hash).
import json, re, sys, hashlib
from pathlib import Path
R = Path(r'@TTNR_SANDBOX@'); T = R / 'work/tekken-phase40-vu0diag/diagnostic/phase40-vu0'
E = R / 'outputs/phase17b/evidence'; O = R / 'outputs/phase42'
inc_p, rt_p = T / 'pipeline.inc', T / 'pipeline-runtime.cpp'
inc = inc_p.read_text(encoding='utf-8'); rt = rt_p.read_text(encoding='utf-8')
assert 'P40_DEAD_MAC' not in inc and 'P40_WD_LIMIT' not in rt, 'already transformed'
cfg = json.loads((E / 'CFG-publications.json').read_text())
MAP17B = {('592', 0x3c8): 0x3a8, ('592', 0x510): 0x4f0, ('1872', 0x8d0): 0x8b0, ('1872', 0xa18): 0x9f8}   # FASE17B_MAPA_CAJONES (MAC rows)
lines = inc.split('\n')
fstart = {m[1]: i for i, l in enumerate(lines) if (m := re.match(r'^static VU0_NATIVE_TARGET Vu0Metrics vu0_native_7A849CC518A9087B_(\d+)\(\)\{', l))}
order = sorted(fstart, key=fstart.get); assert order == ['592', '0', '3120', '1872']
disp = next(i for i, l in enumerate(lines) if l.startswith('static VU0_NATIVE_TARGET Vu0Metrics vu0_native_7A849CC518A9087B(std::uint32_t entry)'))
bounds = {e: (fstart[e], ([fstart[x] for x in order if fstart[x] > fstart[e]] + [disp])[0]) for e in order}
COMMIT = 'commit_packed(r,out);if(out.target>=0&&out.flags)pipe.set_mac(r.mac,r.status);'
STOP = 'if(stop){pipe.flush_q(r);'; WD = 'if(steps==1000000u){std::fprintf(stderr,"[vu0] program did not end\\n");'
report = {'source_sha256_before': {'pipeline.inc': hashlib.sha256(inc.encode()).hexdigest(), 'pipeline-runtime.cpp': hashlib.sha256(rt.encode()).hexdigest()}, 'functions': {}}
for e in order:
    a, b = bounds[e]; labels = {}
    for i in range(a, b):
        m = re.match(r'^L_(\d+):\{', lines[i])
        if m: labels[int(m[1])] = i
    assert len(labels) == 512, (e, len(labels))
    low = {}
    for pc, i in labels.items():
        l = lines[i]; assert l.count(COMMIT) == 1 and l.count(STOP) == 1 and l.count(WD) == 1 and l.count('return {') == 2, (e, pc)
        m = re.search(r'lower_aot\(u,(\d+)u,(\d+)u,', l); low[pc] = (int(m[1]) >> 25) if m else None
        if m: assert int(m[2]) == pc
    st = {s['pc']: s for s in cfg[e]['states']}; reach = set(st)
    pubs = {int(k) for k, x in cfg[e]['pubs'].items() if x['MAC']}
    assert all(x['backdate'] == 0 for k, v in cfg[e]['pubs'].items() for x in v['MAC'])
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
            if p == entry: initial = True   # the call may start here: initial FlagPipe slots (start(r)) are candidates
            work += [(q, d + 1) for q in pred[p]]
        sel[rd] = {'producers': sorted(found), 'initial_slots_possible': initial}; live |= found
    for (fe, rd), prod in MAP17B.items():
        if fe == e: assert sel[rd]['producers'] == [prod] and not sel[rd]['initial_slots_possible'], ('mismatch with phase17B map', e, rd, sel[rd])
    assert set(sel) == {rd for (fe, rd) in MAP17B if fe == e}, (e, readers)
    unreach = set(labels) - reach; live_labels = live | unreach
    dead = sorted(p for p in reach if p not in live)
    for pc, i in labels.items():
        l = lines[i]; kind = 'LIVE' if pc in live_labels else 'DEAD'; pub = 1 if pc in pubs else 0
        l = l.replace(COMMIT, f'P40_COMMIT_{kind}(r,out);P40_CHECK_PUB(out,{pub},{pc}u);if(out.target>=0&&out.flags)P40_SETMAC_{kind}(pipe,r,out);')
        l = l.replace(STOP, 'if(stop){P40_EXIT(r);pipe.flush_q(r);').replace(WD, 'if(steps==P40_WD_LIMIT){P40_EXIT(r);std::fprintf(stderr,"[vu0] program did not end\\n");')
        if low[pc] in (0x18, 0x1A, 0x1B): l = l.replace('lower_aot(u,', f'P40_CHECK_READ({pc}u);lower_aot(u,', 1)
        lines[i] = l
    h = lines[a]; assert h.count('u.pipe=&pipe;') == 1; lines[a] = h.replace('u.pipe=&pipe;', 'u.pipe=&pipe;P40_DECL(r);', 1)
    report['functions'][e] = {'labels': 512, 'reachable': len(reach), 'mac_publications_reachable': len(pubs & reach), 'readers': readers,
                              'selection': {str(k): v for k, v in sel.items()}, 'live_reachable': sorted(live), 'unreachable_treated_live': len(unreach),
                              'dead_reachable': len(dead), 'dead_fraction_of_reachable_publications': len(set(dead) & pubs) / max(1, len(pubs & reach))}
HELPERS = r'''#ifndef P40_WD_LIMIT
#define P40_WD_LIMIT 1000000u
#endif
// phase42 P40_DEAD_MAC (compile-time OFF by default). Experimental exception to the phase17B contract limited to the native image
// 7A849CC518A9087B: FlagPipe publications that no in-program flag reader selects on any path are not published; their MAC/STATUS
// effect is deferred exactly (sticky OR of every publication + last value) and applied before every live publication and every exit.
// See outputs/phase42/EXCEPCION_EXPERIMENTAL_17B_7A849CC518A9087B.md. With the option OFF every macro expands to the original code.
static inline __attribute__((always_inline,target("avx2"))) __m128i p40_dmask(unsigned dest){
    return _mm_cmpgt_epi32(_mm_and_si128(_mm_set1_epi32((int)dest),_mm_setr_epi32(8,4,2,1)),_mm_setzero_si128());
}
// MAC and current STATUS bits of one publication, the same expressions as commit_packed.
static inline __attribute__((always_inline,target("avx2"))) void p40_flags_of(__m128i v,unsigned dest,unsigned &mac,unsigned &cur){
    const auto zero=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7f800000)),_mm_setzero_si128());
    const auto saturated=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7fffffff)),_mm_set1_epi32(0x7fffffff));
    const unsigned z=reverse4(_mm_movemask_ps(_mm_castsi128_ps(zero)))&dest;
    const unsigned s=reverse4(_mm_movemask_ps(_mm_castsi128_ps(v)))&dest;
    const unsigned ov=reverse4(_mm_movemask_ps(_mm_castsi128_ps(saturated)))&dest;
    mac=z|(s<<4)|(ov<<12); cur=(z!=0)|((s!=0)<<1)|((ov!=0)<<3);
}
#if defined(P40_DEAD_MAC) && P40_DEAD_MAC
// Attempt 3: keep the IR the PGO hash is computed on (CFG edges, block order, number of selects) identical to the control.
// Dead label, per publication, mirrors commit_packed + set_mac block by block: the flag block does the REAL remaining work
// (exact sticky OR of the Z/S/O bits, the same two selects as commit_packed's STATUS bits), and the existing
// if(out.target>=0&&out.flags) block records the last value instead of the FlagPipe history. Applying the deferred state is an
// out-of-line call (calls are not part of the hash) at live publications and at every exit (end of program, watchdog).
struct P40Lazy { __m128i v; unsigned dest, acc, pending; };
static inline __attribute__((always_inline,target("avx2"))) void p40_init(P40Lazy &l){ l.v=_mm_setzero_si128(); l.dest=0; l.acc=0; l.pending=0; }
// Dead publication: VF/ACC write exactly as commit_packed; STATUS sticky bits accumulated exactly; MAC/current bits deferred.
static inline __attribute__((always_inline,target("avx2"))) void p40_dead(Vu0Regs &r,const UpperOut &o,P40Lazy &l){
    if(o.target<0)return;
    const auto v=_mm_loadu_si128((const __m128i*)o.value.w);
    if(o.target>0){
        Reg128 &dst=o.target==kAcc?r.acc:r.vf[o.target];
        const auto mask=_mm_cmpgt_epi32(_mm_and_si128(_mm_set1_epi32(o.dest),_mm_setr_epi32(8,4,2,1)),_mm_setzero_si128());
        const auto old=_mm_loadu_si128((const __m128i*)dst.w);
        _mm_storeu_si128((__m128i*)dst.w,_mm_blendv_epi8(old,v,mask));
    }
    if(!o.flags)return;
    const auto dm=p40_dmask(o.dest);
    const auto zero=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7f800000)),_mm_setzero_si128());
    const auto saturated=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7fffffff)),_mm_set1_epi32(0x7fffffff));
    // any lane under dest: same truth values as (z!=0), (s!=0), (ov!=0) in commit_packed (bit order is irrelevant for !=0)
    const unsigned z=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_and_si128(zero,dm)));
    const unsigned s=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_and_si128(v,dm)));
    const unsigned ov=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_and_si128(saturated,dm)));
    l.acc|=(z!=0)|((s!=0)<<1)|((ov!=0)<<3);
}
// Inside the original if(out.target>=0&&out.flags): remember the last publication (instead of FlagPipe::set_mac).
static inline __attribute__((always_inline,target("avx2"))) void p40_mark(P40Lazy &l,const UpperOut &o){
    l.v=_mm_loadu_si128((const __m128i*)o.value.w); l.dest=o.dest; l.pending=1u;
}
// Out of line: identical to having run commit_packed's flag part for every deferred publication in order:
// status_n = (status_0 & 0xFF0) | (OR cur_i) << 6 | cur_n,  mac_n = mac(last).
static __attribute__((noinline,target("avx2"))) void p40_apply(Vu0Regs &r,P40Lazy &l){
    if(!l.pending)return;
    unsigned mac,cur; p40_flags_of(l.v,l.dest,mac,cur);
    r.mac=mac; r.status=(r.status&0xff0u)|cur|(l.acc<<6);
    l.acc=0; l.pending=0;
}
static inline __attribute__((always_inline,target("avx2"))) void p40_live(Vu0Regs &r,const UpperOut &o,P40Lazy &l){ p40_apply(r,l); commit_packed(r,o); }
#if defined(P40_DEAD_MAC_VERIFY) && P40_DEAD_MAC_VERIFY
// Verification build only: a shadow of the ORIGINAL flag state and FlagPipe history (every publication), compared at every flag
// read, every exit and against the static publication table. Any difference aborts.
struct P40Shadow { vuops::FlagPipe pipe; std::uint32_t mac, status; };
static inline __attribute__((target("avx2"))) void p40_shadow_commit(P40Shadow &s,const UpperOut &o){
    if(o.target<0||!o.flags)return;
    unsigned mac,cur; p40_flags_of(_mm_loadu_si128((const __m128i*)o.value.w),o.dest,mac,cur);
    s.mac=mac; s.status=(s.status&0xff0u)|cur|(cur<<6);
}
// STATUS bits 4-5 (I/D) are written directly by DIV/SQRT/RSQRT (ps2/vu.hpp) in both versions and preserved by every commit; the
// shadow does not model them, so the exit check excludes them (the full Cpu incl. those bits is compared by PS2_VU0_MODE=check).
[[noreturn]] static void p40_fail(const char *what,unsigned pc,std::uint32_t a,std::uint32_t b){std::fprintf(stderr,"[p40-verify] %s pc %04X got %08X expected %08X\n",what,pc,a,b);std::fflush(stderr);std::abort();}
#define P40_DECL(r) P40Lazy lz;p40_init(lz);P40Shadow sh;sh.pipe.start(r);sh.mac=(r).mac;sh.status=(r).status
#define P40_COMMIT_LIVE(r,o) (p40_shadow_commit(sh,o),p40_live(r,o,lz))
#define P40_COMMIT_DEAD(r,o) (p40_shadow_commit(sh,o),p40_dead(r,o,lz))
#define P40_SETMAC_LIVE(p,r,o) ((p).set_mac((r).mac,(r).status),sh.pipe.t=(p).t,sh.pipe.set_mac(sh.mac,sh.status))
#define P40_SETMAC_DEAD(p,r,o) (p40_mark(lz,o),sh.pipe.t=(p).t,sh.pipe.set_mac(sh.mac,sh.status))
#define P40_CHECK_PUB(o,e,pc) (((((o).target>=0&&(o).flags)?1:0)!=(e))?p40_fail("publication-table",pc,(((o).target>=0&&(o).flags)?1u:0u),(e)):(void)0)
#define P40_CHECK_READ(pc) (sh.pipe.t=pipe.t,(pipe.mac()!=sh.pipe.mac())?p40_fail("FMAND/FMEQ/FMOR value",pc,pipe.mac(),sh.pipe.mac()):(void)0)
#define P40_EXIT(r) (p40_apply(r,lz),((r).mac!=sh.mac)?p40_fail("exit MAC",0,(r).mac,sh.mac):(void)0,(((r).status&~0x30u)!=(sh.status&~0x30u))?p40_fail("exit STATUS",0,(r).status,sh.status):(void)0)
#else
#define P40_DECL(r) P40Lazy lz;p40_init(lz)
#define P40_COMMIT_LIVE(r,o) p40_live(r,o,lz)
#define P40_COMMIT_DEAD(r,o) p40_dead(r,o,lz)
#define P40_SETMAC_LIVE(p,r,o) (p).set_mac((r).mac,(r).status)
#define P40_SETMAC_DEAD(p,r,o) p40_mark(lz,o)
#define P40_CHECK_PUB(o,e,pc) ((void)0)
#define P40_CHECK_READ(pc) ((void)0)
#define P40_EXIT(r) p40_apply(r,lz)
#endif
#else
#define P40_DECL(r) ((void)0)
#define P40_COMMIT_LIVE(r,o) commit_packed(r,o)
#define P40_COMMIT_DEAD(r,o) commit_packed(r,o)
#define P40_SETMAC_LIVE(p,r,o) (p).set_mac((r).mac,(r).status)
#define P40_SETMAC_DEAD(p,r,o) (p).set_mac((r).mac,(r).status)
#define P40_CHECK_PUB(o,e,pc) ((void)0)
#define P40_CHECK_READ(pc) ((void)0)
#define P40_EXIT(r) ((void)0)
#endif
'''
inc2 = '\n'.join(lines)
anchor = '// SPDX-License-Identifier: GPL-3.0-or-later'; k = inc2.index(anchor); assert inc2.index('commit_packed') < k
inc2 = inc2[:k] + HELPERS + inc2[k:]
# p40_flags_of must use the same lane-order code as commit_packed when R4 is on
inc2 = inc2.replace('''    const unsigned z=reverse4(_mm_movemask_ps(_mm_castsi128_ps(zero)))&dest;
    const unsigned s=reverse4(_mm_movemask_ps(_mm_castsi128_ps(v)))&dest;
    const unsigned ov=reverse4(_mm_movemask_ps(_mm_castsi128_ps(saturated)))&dest;
    mac=''', '''#if defined(P40_REVERSE4_SHUFFLE) && P40_REVERSE4_SHUFFLE
    const unsigned z=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_shuffle_epi32(zero,0x1B)))&dest;
    const unsigned s=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_shuffle_epi32(v,0x1B)))&dest;
    const unsigned ov=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_shuffle_epi32(saturated,0x1B)))&dest;
#else
    const unsigned z=reverse4(_mm_movemask_ps(_mm_castsi128_ps(zero)))&dest;
    const unsigned s=reverse4(_mm_movemask_ps(_mm_castsi128_ps(v)))&dest;
    const unsigned ov=reverse4(_mm_movemask_ps(_mm_castsi128_ps(saturated)))&dest;
#endif
    mac=''', 1)
# interpreter watchdog: same limit macro (default identical value); the VU1 run_fast loop is not touched
n1 = rt.count("    for (std::uint32_t steps = 0; steps < 1'000'000; ++steps) {"); assert n1 == 1
rt2 = rt.replace("    for (std::uint32_t steps = 0; steps < 1'000'000; ++steps) {", "    for (std::uint32_t steps = 0; steps < P40_WD_LIMIT; ++steps) {")
assert rt2.count('if(n==0){g_vu0_last={1000000u,pipe.t,pipe.stalls};if(!g_vu0_reference){++g_vu0_interp_calls;g_vu0_interp_steps+=1000000u;}}') == 1
rt2 = rt2.replace('if(n==0){g_vu0_last={1000000u,pipe.t,pipe.stalls};if(!g_vu0_reference){++g_vu0_interp_calls;g_vu0_interp_steps+=1000000u;}}',
                  'if(n==0){g_vu0_last={P40_WD_LIMIT,pipe.t,pipe.stalls};if(!g_vu0_reference){++g_vu0_interp_calls;g_vu0_interp_steps+=P40_WD_LIMIT;}}')
k = rt2.index('#ifdef PS2_VU0_GENERATED'); rt2 = rt2[:k] + '#ifndef P40_WD_LIMIT\n#define P40_WD_LIMIT 1000000u\n#endif\n' + rt2[k:]
if '--dry' not in sys.argv:
    inc_p.write_text(inc2, encoding='utf-8', newline='\r\n'); rt_p.write_text(rt2, encoding='utf-8', newline='\r\n')   # files are CRLF
report['source_sha256_after'] = {'pipeline.inc': hashlib.sha256(inc2.encode()).hexdigest(), 'pipeline-runtime.cpp': hashlib.sha256(rt2.encode()).hexdigest()}
(O / 'static').mkdir(parents=True, exist_ok=True); (O / 'static/transform42.json').write_text(json.dumps(report, indent=1))
for e, f in report['functions'].items(): print(e, {k: v for k, v in f.items() if k not in ('live_reachable',)})
