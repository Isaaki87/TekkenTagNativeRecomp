# _F67_STORAGE_GUARD_
# Operación Native 592, candidata C1: genera src/pipeline_c1.inc a partir del pipeline.inc de fast3 (que NO se modifica).
# Cambio exacto: los bits pegajosos de STATUS de las publicaciones muertas (Dead MAC, fase 42) se acumulan en tres vectores locales
# (min del campo exponente, OR del signo, max del valor absoluto) y se pliegan en P40Lazy::acc justo antes de cada p40_apply
# (publicación viva y salidas). p40_apply es el único lector de acc, así que su valor en cada punto de aplicación es idéntico.
# Reversión: compilar con -DN592_STICKY_VEC=0 produce exactamente las macros originales.
import hashlib
from pathlib import Path
P = Path(__file__).resolve().parent
src = (P.parent / 'claude/rescate/build/fast3/pipeline.inc').read_text()
anchor = 'static inline __attribute__((always_inline,target("avx2,fma"))) void p40_live('
assert src.count(anchor) == 1
helpers = r'''#ifndef N592_STICKY_VEC
#define N592_STICKY_VEC 1
#endif
#if N592_STICKY_VEC
// Native 592 C1: sticky Z/S/O of dead publications kept as packed accumulators (no MOVMSK/SETcc per publication).
//   Z: some lane under dest has exponent field 0      <=> min over (exp field, masked-out lanes forced to 0x7f800000) == 0
//   S: some lane under dest has the sign bit           <=> sign bit of OR over (v & dm)
//   O: some lane under dest has |v| == 0x7fffffff      <=> max over (|v| & dm) == 0x7fffffff (0x7fffffff is the largest |v|)
struct N592Sticky { __m128i zmin, sor, omax; };
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_sinit(N592Sticky &s){
    s.zmin=_mm_set1_epi32(0x7f800000); s.sor=_mm_setzero_si128(); s.omax=_mm_setzero_si128();
}
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_sacc(N592Sticky &s,__m128i v,unsigned dest){
    const auto dm=p40_dmask(dest), ex=_mm_set1_epi32(0x7f800000);
    s.zmin=_mm_min_epu32(s.zmin,_mm_or_si128(_mm_and_si128(v,ex),_mm_andnot_si128(dm,ex)));
    s.sor=_mm_or_si128(s.sor,_mm_and_si128(v,dm));
    s.omax=_mm_max_epu32(s.omax,_mm_and_si128(_mm_and_si128(v,_mm_set1_epi32(0x7fffffff)),dm));
}
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_sfold(P40Lazy &l,N592Sticky &s){
    const unsigned z=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(s.zmin,_mm_setzero_si128())));
    const unsigned sg=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(s.sor));
    const unsigned ov=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpeq_epi32(s.omax,_mm_set1_epi32(0x7fffffff))));
    l.acc|=(z!=0)|((sg!=0)<<1)|((ov!=0)<<3);
    n592_sinit(s);
}
// Same as p40_dead except the sticky bits, which go to the packed accumulators.
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_dead(Vu0Regs &r,const UpperOut &o,P40Lazy &l,N592Sticky &s){
    (void)l;
    if(o.target<0)return;
    const auto v=_mm_loadu_si128((const __m128i*)o.value.w);
    if(o.target>0){
        Reg128 &dst=o.target==kAcc?r.acc:r.vf[o.target];
        const auto mask=_mm_cmpgt_epi32(_mm_and_si128(_mm_set1_epi32(o.dest),_mm_setr_epi32(8,4,2,1)),_mm_setzero_si128());
        const auto old=_mm_loadu_si128((const __m128i*)dst.w);
        _mm_storeu_si128((__m128i*)dst.w,_mm_blendv_epi8(old,v,mask));
    }
    if(!o.flags)return;
    n592_sacc(s,v,o.dest);
}
#endif
'''
out = src.replace(anchor, helpers + anchor)
# macros: normal Dead-MAC branch and verification branch
rep = [
 ('#define P40_DECL(r) P40Lazy lz;p40_init(lz);P40Shadow sh;sh.pipe.start(r);sh.mac=(r).mac;sh.status=(r).status',
  '#if N592_STICKY_VEC\n#define P40_DECL(r) P40Lazy lz;p40_init(lz);N592Sticky n5;n592_sinit(n5);P40Shadow sh;sh.pipe.start(r);sh.mac=(r).mac;sh.status=(r).status\n'
  '#define P40_COMMIT_LIVE(r,o) (p40_shadow_commit(sh,o),n592_sfold(lz,n5),p40_live(r,o,lz))\n'
  '#define P40_COMMIT_DEAD(r,o) (p40_shadow_commit(sh,o),n592_dead(r,o,lz,n5))\n'
  '#define P40_EXIT(r) (n592_sfold(lz,n5),p40_apply(r,lz),((r).mac!=sh.mac)?p40_fail("exit MAC",0,(r).mac,sh.mac):(void)0,((r).status!=sh.status)?p40_fail("exit STATUS",0,(r).status,sh.status):(void)0)\n'
  '#else\n#define P40_DECL(r) P40Lazy lz;p40_init(lz);P40Shadow sh;sh.pipe.start(r);sh.mac=(r).mac;sh.status=(r).status'),
 ('#define P40_COMMIT_LIVE(r,o) (p40_shadow_commit(sh,o),p40_live(r,o,lz))\n#define P40_COMMIT_DEAD(r,o) (p40_shadow_commit(sh,o),p40_dead(r,o,lz))\n',
  '#define P40_COMMIT_LIVE(r,o) (p40_shadow_commit(sh,o),p40_live(r,o,lz))\n#define P40_COMMIT_DEAD(r,o) (p40_shadow_commit(sh,o),p40_dead(r,o,lz))\n'
  '#define P40_EXIT(r) (p40_apply(r,lz),((r).mac!=sh.mac)?p40_fail("exit MAC",0,(r).mac,sh.mac):(void)0,((r).status!=sh.status)?p40_fail("exit STATUS",0,(r).status,sh.status):(void)0)\n#endif\n'),
 ('#define P40_EXIT(r) (p40_apply(r,lz),((r).mac!=sh.mac)?p40_fail("exit MAC",0,(r).mac,sh.mac):(void)0,((r).status!=sh.status)?p40_fail("exit STATUS",0,(r).status,sh.status):(void)0)\n#else\n#define P40_DECL(r) P40Lazy lz;p40_init(lz)\n',
  '#else\n#if N592_STICKY_VEC\n#define P40_DECL(r) P40Lazy lz;p40_init(lz);N592Sticky n5;n592_sinit(n5)\n#define P40_COMMIT_LIVE(r,o) (n592_sfold(lz,n5),p40_live(r,o,lz))\n'
  '#define P40_COMMIT_DEAD(r,o) n592_dead(r,o,lz,n5)\n#define P40_EXIT(r) (n592_sfold(lz,n5),p40_apply(r,lz))\n#else\n#define P40_DECL(r) P40Lazy lz;p40_init(lz)\n'),
 ('#define P40_EXIT(r) p40_apply(r,lz)\n#endif\n#else\n#define P40_DECL(r) ((void)0)',
  '#define P40_EXIT(r) p40_apply(r,lz)\n#endif\n#endif\n#else\n#define P40_DECL(r) ((void)0)'),
]
for a, b in rep:
    assert out.count(a) == 1, a[:80]; out = out.replace(a, b, 1)
# in the N592 branches the generic P40_COMMIT_LIVE/DEAD/EXIT lines that follow must not redefine: wrap them
out = out.replace('#define P40_COMMIT_LIVE(r,o) p40_live(r,o,lz)\n#define P40_COMMIT_DEAD(r,o) p40_dead(r,o,lz)\n',
                  '#define P40_COMMIT_LIVE(r,o) p40_live(r,o,lz)\n#define P40_COMMIT_DEAD(r,o) p40_dead(r,o,lz)\n#define P40_EXIT(r) p40_apply(r,lz)\n#endif\n', 1)
out = out.replace('#define P40_CHECK_READ(pc) ((void)0)\n#define P40_EXIT(r) p40_apply(r,lz)\n#endif\n#endif\n', '#define P40_CHECK_READ(pc) ((void)0)\n#endif\n', 1)
# verification builds only (P40_DEAD_MAC_VERIFY): the original shadow helper lacks the avx2 target attribute and does not compile; fix it here
a = 'static inline void p40_shadow_commit(P40Shadow &s,const UpperOut &o){'
assert out.count(a) == 1; out = out.replace(a, 'static inline __attribute__((target("avx2,fma"))) void p40_shadow_commit(P40Shadow &s,const UpperOut &o){')
(P / 'src').mkdir(exist_ok=True); (P / 'src/pipeline_c1.inc').write_text(out)
print('pipeline_c1.inc', hashlib.sha256(out.encode()).hexdigest())
