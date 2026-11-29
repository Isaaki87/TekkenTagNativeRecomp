# _F67_STORAGE_GUARD_
# Segunda ofensiva VU0: candidatas aisladas sobre C1 (src/pipeline_c1.inc, que no se modifica).
#  G1 : guardas exactas reformuladas (mismo dominio, demostrado por barrido de todos los pares de exponentes en test/guardas.cpp):
#       MUL: zl = min(ea,eb)==0 ; bad = !zl & (max(ea,eb)==255 | |ea+eb-266| > 114)      (25 <= ea+eb-127 <= 253  <=>  |ea+eb-266| <= 114)
#       ADD: ehi/elo ya son max/min de los exponentes (el intercambio ordena por |x|, que ordena por exponente), luego
#            ea>253|eb>253 <=> ehi>253 y bad = !zlo & |ehi-139| > 114                     (25 <= ehi <= 253 <=> |ehi-139| <= 114)
#  S1 : bits pegajosos en UN solo vector (bit31 = signo, bit0 = Z, bit1 = O por carril) para evitar los derrames de los 3 acumuladores de C1
#       (hipótesis distinta de C3: C3 extraía a un registro general con PACK+PMOVMSKB en cada publicación).
import hashlib, sys
from pathlib import Path
P = Path(__file__).resolve().parent; N = P.parent
base = (N / 'src/pipeline_c1.inc').read_text()
def g1(t):
    a = '''    const __m128i zl = _mm_or_si128(_mm_cmpeq_epi32(ea, z), _mm_cmpeq_epi32(eb, z));
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(ea, e255), _mm_cmpeq_epi32(eb, e255)),
                                     _mm_or_si128(_mm_cmpgt_epi32(_mm_set1_epi32(25), e), _mm_cmpgt_epi32(e, _mm_set1_epi32(253)))));'''
    b = '''    // G1 (Native 592, segunda ofensiva): mismo dominio exacto, menos operaciones vectoriales
    const __m128i zl = _mm_cmpeq_epi32(_mm_min_epu32(ea, eb), z);
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_cmpeq_epi32(_mm_max_epu32(ea, eb), e255),
                                     _mm_cmpgt_epi32(_mm_abs_epi32(_mm_sub_epi32(_mm_add_epi32(ea, eb), _mm_set1_epi32(266))), _mm_set1_epi32(114))));
    (void)e;'''
    assert t.count(a) == 1, 'mul'; t = t.replace(a, b)
    a = '''    const __m128i bad = _mm_andnot_si128(zlo, _mm_or_si128(_mm_or_si128(_mm_cmpgt_epi32(ea, _mm_set1_epi32(253)), _mm_cmpgt_epi32(eb, _mm_set1_epi32(253))),
                                     _mm_cmpgt_epi32(_mm_set1_epi32(25), ehi)));'''
    b = '''    // G1: ehi = max(ea,eb) (swap ordena por |x|), asi que ea>253|eb>253 <=> ehi>253; 25<=ehi<=253 <=> |ehi-139|<=114
    const __m128i bad = _mm_andnot_si128(zlo, _mm_cmpgt_epi32(_mm_abs_epi32(_mm_sub_epi32(ehi, _mm_set1_epi32(139))), _mm_set1_epi32(114)));'''
    assert t.count(a) == 1, 'add'; return t.replace(a, b)
def s1(t):
    a = t.index('struct N592Sticky { __m128i zmin, sor, omax; };'); b = t.index('// Same as p40_dead except the sticky bits')
    new = '''// S1 (segunda ofensiva): un solo acumulador vectorial; por carril bajo dest: bit31 = signo (S), bit0 = exponente 0 (Z), bit1 = |v|==0x7fffffff (O).
struct N592Sticky { __m128i bits; };
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_sinit(N592Sticky &s){ s.bits=_mm_setzero_si128(); }
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_sacc(N592Sticky &s,__m128i v,unsigned dest){
    const auto dm=p40_dmask(dest);
    const auto zm=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7f800000)),_mm_setzero_si128());
    const auto om=_mm_cmpeq_epi32(_mm_and_si128(v,_mm_set1_epi32(0x7fffffff)),_mm_set1_epi32(0x7fffffff));
    const auto t=_mm_or_si128(_mm_and_si128(v,_mm_set1_epi32((int)0x80000000u)),_mm_or_si128(_mm_srli_epi32(zm,31),_mm_slli_epi32(_mm_srli_epi32(om,31),1)));
    s.bits=_mm_or_si128(s.bits,_mm_and_si128(t,dm));
}
static inline __attribute__((always_inline,target("avx2,fma"))) void n592_sfold(P40Lazy &l,N592Sticky &s){
    const unsigned z=!_mm_testz_si128(s.bits,_mm_set1_epi32(1));
    const unsigned sg=(unsigned)_mm_movemask_ps(_mm_castsi128_ps(s.bits))!=0;
    const unsigned ov=!_mm_testz_si128(s.bits,_mm_set1_epi32(2));
    l.acc|=z|(sg<<1)|(ov<<3);
    n592_sinit(s);
}
'''
    return t[:a] + new + t[b:]
out = {'g1': g1(base), 's1': s1(base), 'g1s1': s1(g1(base))}
for k, v in out.items():
    (N / f'src/pipeline_{k}.inc').write_text(v); print(k, hashlib.sha256(v.encode()).hexdigest())
# G2 = G1 con la guarda MUL sobre los campos de exponente sin desplazar: fa = av & 0x7f800000, fb = bv & 0x7f800000
#   zl  <=> min_u(fa,fb) == 0 ; 255 <=> max_u(fa,fb) == 0x7f800000 ; 152 <= ea+eb <= 380 <=> |fa+fb - (266<<23)| <= (114<<23)
#   (fa+fb <= 0xFF000000 no desborda en 32 bits sin signo; la resta da un entero con signo en [-266<<23, 244<<23], abs exacto)
def g2(t):
    t = g1(t)
    a = '''    const __m128i zl = _mm_cmpeq_epi32(_mm_min_epu32(ea, eb), z);
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_cmpeq_epi32(_mm_max_epu32(ea, eb), e255),
                                     _mm_cmpgt_epi32(_mm_abs_epi32(_mm_sub_epi32(_mm_add_epi32(ea, eb), _mm_set1_epi32(266))), _mm_set1_epi32(114))));'''
    b = '''    const __m128i fa = _mm_and_si128(av, _mm_set1_epi32(0x7f800000)), fb = _mm_and_si128(bv, _mm_set1_epi32(0x7f800000));
    const __m128i zl = _mm_cmpeq_epi32(_mm_min_epu32(fa, fb), z);
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_cmpeq_epi32(_mm_max_epu32(fa, fb), _mm_set1_epi32(0x7f800000)),
                                     _mm_cmpgt_epi32(_mm_abs_epi32(_mm_sub_epi32(_mm_add_epi32(fa, fb), _mm_set1_epi32(266 << 23))), _mm_set1_epi32(114 << 23))));
    (void)ea; (void)eb;'''
    assert t.count(a) == 1, 'g2'; return t.replace(a, b)
v = g2(base); (N / 'src/pipeline_g2.inc').write_text(v); print('g2', hashlib.sha256(v.encode()).hexdigest())
# G2 RECHAZADA por la prueba exhaustiva (266<<23 desborda int32: abs inexacto). G2b: rango sin signo exacto sobre los campos sin desplazar:
#   152 <= ea+eb <= 380  <=>  (fa+fb) - (152<<23)  <=_u  (228<<23)   (fa+fb en [0, 0xFF000000]; la resta modular es exacta como sin signo)
def g2b(t):
    t = g1(t)
    a = '''    const __m128i zl = _mm_cmpeq_epi32(_mm_min_epu32(ea, eb), z);
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_cmpeq_epi32(_mm_max_epu32(ea, eb), e255),
                                     _mm_cmpgt_epi32(_mm_abs_epi32(_mm_sub_epi32(_mm_add_epi32(ea, eb), _mm_set1_epi32(266))), _mm_set1_epi32(114))));'''
    b = '''    const __m128i fa = _mm_and_si128(av, _mm_set1_epi32(0x7f800000)), fb = _mm_and_si128(bv, _mm_set1_epi32(0x7f800000));
    const __m128i zl = _mm_cmpeq_epi32(_mm_min_epu32(fa, fb), z);
    const __m128i rs = _mm_sub_epi32(_mm_add_epi32(fa, fb), _mm_set1_epi32(152 << 23));
    const __m128i bad = _mm_andnot_si128(zl, _mm_or_si128(_mm_cmpeq_epi32(_mm_max_epu32(fa, fb), _mm_set1_epi32(0x7f800000)),
                                     _mm_xor_si128(_mm_cmpeq_epi32(_mm_min_epu32(rs, _mm_set1_epi32(228 << 23)), rs), _mm_set1_epi32(-1))));
    (void)ea; (void)eb;'''
    assert t.count(a) == 1, 'g2b'; return t.replace(a, b)
v = g2b(base); (N / 'src/pipeline_g2b.inc').write_text(v); print('g2b', hashlib.sha256(v.encode()).hexdigest())
