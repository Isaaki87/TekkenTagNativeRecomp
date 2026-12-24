# DOBLE FILO H6 E-DIV, phases 1-2. Creates the variant headers in ediv/src (originals untouched) and runs the H5 battery on them.
#  fpu.hpp      : original + NEW ps2::fp::div_rn (EE DIV.S, normal results rounded to nearest-even, exact integer quotient, no double rounding).
#                 ps2::fp::div itself is left byte-identical: it is an inline function shared with VU0 macro DIV (vu.hpp) and compiled into
#                 objects that are NOT rebuilt (vu_micro, VU1/A1, runtime); changing its body would create two different definitions of the same
#                 inline symbol in one link (ODR) and would also change VU behaviour, which is outside DIV.S.
#  generated.hpp: original with fpu_div() (the only DIV.S entry point of the generated EE code) calling fp::div_rn instead of fp::div.
# Special handling kept: flush of denormal operands, x/0 and 0/0 -> sign|0x7FFFFFFF + invalid, 0/x -> signed 0, truncated result exponent <= 0
# -> signed 0, > 255 -> sign|0x7FFFFFFF, exponent-255 operands treated as finite numbers (as fp::div). Only the mantissa rounding changes.
import pathlib,subprocess,json,hashlib
E=pathlib.Path(__file__).resolve().parent;O=E.parents[1];W=O.parent/'work/tekken-phase62b-alpha/runtime/include/ps2'
H5=O/'doble_filo/t3/h5';ENV=O/'phase9/scripts/env.cmd'
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def rep(s,old,new):assert s.count(old)==1,old[:80];return s.replace(old,new)
S=E/'src';S.mkdir(parents=True,exist_ok=True)
fpu=(W/'fpu.hpp').read_text(encoding='utf-8')
DIVRN='''
// H6 E-DIV (experimental): EE FPU DIV.S with round-to-nearest-even on normal results. Same special handling as div(); the exact quotient
// of the 24-bit mantissas is computed in integers (no host float, no double rounding); only the final mantissa rounding differs from div().
inline Result div_rn(std::uint32_t a, std::uint32_t b) {
    a = flush(a);
    b = flush(b);
    const std::uint32_t sign = (a ^ b) & kSign;
    if (!(b & kAbs)) return {sign | kAbs, true};
    if (!(a & kAbs)) return {sign, false};
    const std::uint64_t num = static_cast<std::uint64_t>(mantissa(a)) << 25;
    const std::uint32_t den = mantissa(b);
    const std::uint64_t q = num / den, r = num % den;           // q in [2^24, 2^26)
    const bool big = (q >> 25) != 0;                            // quotient of mantissas >= 1
    const int sh = big ? 2 : 1;
    int e = static_cast<int>(exponent(a)) - static_cast<int>(exponent(b)) + (big ? 127 : 126);
    if (e > 255) return {sign | kAbs, false};                   // as div(): overflow -> sign|0x7FFFFFFF
    if (e <= 0) return {sign, false};                           // as div(): underflow -> signed zero (no rounding up into normals)
    std::uint32_t m = static_cast<std::uint32_t>(q >> sh);      // 24-bit mantissa (truncated)
    const std::uint64_t dropped = q & ((1u << sh) - 1u), half = 1u << (sh - 1);
    if (dropped > half || (dropped == half && (r != 0 || (m & 1u)))) {
        if (++m == 0x1000000u) {
            m >>= 1;
            if (++e > 255) return {sign | kAbs, false};
        }
    }
    return {pack(sign, e, m), false};
}
'''
fpu=rep(fpu,'inline std::uint32_t sqrt(std::uint32_t a) {',DIVRN.lstrip('\n')+'\ninline std::uint32_t sqrt(std::uint32_t a) {')
(S/'fpu.hpp').write_text(fpu,encoding='utf-8',newline='')
gen=(W/'generated.hpp').read_text(encoding='utf-8')
gen=rep(gen,'inline void fpu_div(Cpu &c, unsigned fd, std::uint32_t a, std::uint32_t b) {\n    const fp::Result r = fp::div(a, b);',
            'inline void fpu_div(Cpu &c, unsigned fd, std::uint32_t a, std::uint32_t b) {\n    const fp::Result r = fp::div_rn(a, b);  // H6 E-DIV: DIV.S rounds to nearest')
(S/'generated.hpp').write_text(gen,encoding='utf-8',newline='')
# ---- unit harness: same input/output format as H5, old fp::div and new fp::div_rn side by side ----
(E/'unitaria').mkdir(exist_ok=True)
(E/'unitaria/divs_ediv.cpp').write_text('''// H6 unit test: fp::div (unchanged) and fp::div_rn (E-DIV) from the VARIANT fpu.hpp, + cvt_w_s.
#include <cstdio>
#include "fpu.hpp"
int main(int, char **argv) {
    std::FILE *f = std::fopen(argv[1], "r");
    if (!f) return 1;
    unsigned a, b;
    while (std::fscanf(f, "%x %x", &a, &b) == 2) {
        const ps2::fp::Result o = ps2::fp::div(a, b), n = ps2::fp::div_rn(a, b);
        std::printf("%08X %08X %08X %08X %d %08X %08X %d\\n", a, b, o.value, ps2::fp::cvt_w_s(o.value), o.invalid, n.value, ps2::fp::cvt_w_s(n.value), n.invalid);
    }
    return 0;
}
''',encoding='utf-8')
p=subprocess.run(f'call "{ENV}" "C:\\Program Files\\LLVM\\bin\\clang++.exe" -O3 -std=gnu++20 -I"{S}" divs_ediv.cpp -o divs_ediv.exe',shell=True,cwd=E/'unitaria',capture_output=True,text=True)
(E/'unitaria/compilar.log').write_text(p.stdout+p.stderr);assert p.returncode==0,p.stderr[-2000:]
out=subprocess.run([str(E/'unitaria/divs_ediv.exe'),str(H5/'casos.txt')],capture_output=True,text=True).stdout
(E/'unitaria/divs_ediv.out').write_text(out)
# ---- compare: exact RN reference (from H5 comparar), old native output, PCSX2 recompiler column ----
cmp=json.loads((H5/'comparar_h5.json').read_text())
nat=[l.split() for l in (H5/'divs_nativo.out').read_text().splitlines()]
pcs=[l.split() for l in (H5/'divs_pcsx2.out').read_text().splitlines() if not l.startswith('#')]
new=[l.split() for l in out.splitlines()]
import sys;sys.path.insert(0,str(H5))
from fractions import Fraction as F
def val(u):
    e=(u>>23)&255;m=u&0x7FFFFF;s=-1 if u>>31 else 1
    return F(0) if e==0 else s*F(m|0x800000,1<<23)*F(2)**(e-127)
def rn_bits(q):
    if q==0:return 0
    s=0x80000000 if q<0 else 0;a=abs(q);e=a.numerator.bit_length()-a.denominator.bit_length()
    while F(2)**e>a:e-=1
    while F(2)**(e+1)<=a:e+=1
    if e<-126:return s
    m=a/F(2)**(e-23);n=m.numerator//m.denominator;r=m-n
    if r>F(1,2) or (r==F(1,2) and n&1):n+=1
    if n==1<<24:n>>=1;e+=1
    if e>127:return s|0x7F7FFFFF
    return s|((e+127)<<23)|(n&0x7FFFFF)
res={'normales':0,'rn_exacto_ok':0,'rn_vs_pcsx2_recomp_ok':0,'div_original_sin_cambio':0,'especiales':[],'discrepancias':[]}
for i,(n,o,p_) in enumerate(zip(new,nat,pcs)):
    a,b=int(n[0],16),int(n[1],16);old,newv=int(n[2],16),int(n[5],16)
    res['div_original_sin_cambio']+=(n[2]==o[2] and n[3]==o[3])
    ea,eb=(a>>23)&255,(b>>23)&255
    if ea not in(0,255) and eb not in(0,255):
        q=val(a)/val(b);ref=rn_bits(q)
        # reference clamp differs only for overflow (PCSX2-style 0x7F7FFFFF); our kept overflow value is sign|0x7FFFFFFF
        trunc_e=((old>>23)&255)
        if ref & 0x7FFFFFFF==0x7F7FFFFF and old&0x7FFFFFFF==0x7FFFFFFF:ref=old
        if old&0x7FFFFFFF==0 and ref&0x7FFFFFFF!=0 and q!=0:ref=old   # underflow kept as before (truncated exponent <= 0)
        res['normales']+=1;ok=newv==ref;res['rn_exacto_ok']+=ok
        res['rn_vs_pcsx2_recomp_ok']+=newv==int(p_[5],16)
        if not ok and len(res['discrepancias'])<20:res['discrepancias'].append(n)
    else:
        res['especiales'].append({'a':n[0],'b':n[1],'antes':n[2],'ahora':n[5],'cvt_antes':n[3],'cvt_ahora':n[6],'igual':n[2]==n[5] and n[4]==n[7]})
names=json.load(open(H5/'casos_nombres.json'))
res['objetivos']={names[k][0]:{'antes':new[k][2],'cvt_antes':int(new[k][3],16),'ahora':new[k][5],'cvt_ahora':int(new[k][6],16)} for k in range(len(names))}
res['hashes']={'src/fpu.hpp':sha(S/'fpu.hpp'),'src/generated.hpp':sha(S/'generated.hpp'),'orig fpu.hpp':sha(W/'fpu.hpp'),'orig generated.hpp':sha(W/'generated.hpp'),
               'unitaria/divs_ediv.exe':sha(E/'unitaria/divs_ediv.exe'),'unitaria/divs_ediv.out':sha(E/'unitaria/divs_ediv.out'),'casos.txt':sha(H5/'casos.txt')}
res['total_casos']=len(new);res['aprobado']=(res['rn_exacto_ok']==res['normales'] and res['div_original_sin_cambio']==len(new) and all(x['igual'] for x in res['especiales']))
(E/'fase2_unitaria.json').write_text(json.dumps(res,indent=1),encoding='utf-8')
print(json.dumps({k:v for k,v in res.items() if k not in('objetivos','especiales')},indent=1))
for k,v in list(res['objetivos'].items())[:5]+[x for x in res['objetivos'].items() if '100/0.1' in x[0]]:print(k,v)
print('especiales distintos:',[x for x in res['especiales'] if not x['igual']])
