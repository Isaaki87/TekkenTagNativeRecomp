from pathlib import Path
import re,json,shutil
ROOT=Path('@TTNR_SANDBOX@')
OUT=Path(__file__).resolve().parents[1]
HERE=OUT/'scripts'
source=ROOT/'work/phase4-source'
def put(path,text):
 if not path.exists() or path.read_text()!=text:path.write_text(text)
original=(source/'generated/vu0/vu0_exact.inc').read_text()
helper=(OUT/'src/simd_mul_donor.inc').read_text()
# Retain donor provenance and license for the multiplication helper.
helper=helper.replace('always_inline))','always_inline,target("avx2")))')
add=(OUT/'src/packed_add.inc').read_text()
upper,rest=original.split('static inline __attribute__((always_inline)) void lower_aot',1)
changed=0
def vec(m):
 global changed
 line=m[0]
 if 'return lanes(' not in line:return line
 expr=re.search(r'return (fp::(?:add|sub|mul)\(.*\)); \}\);',line)
 if not expr:return line
 x=expr[1]
 # Vectorize arithmetic expression tree, preserving MUL then ADD truncation.
 x=x.replace('acc.w[i]','acc').replace('s.w[i]','s').replace('t.w[i]','t')
 for operand in ['b','r.q','r.i']:
  x=re.sub(r'(?<![\w.])'+re.escape(operand)+r'(?![\w.])','broadcast_mul('+operand+')',x)
 x=x.replace('fp::add(','exact_add4(').replace('fp::sub(','exact_sub4(').replace('fp::mul(','exact_mul4(')
 changed+=1
 return line.replace('return lanes(', '{const Reg128 packed='+x+';return lanes(').replace(expr[1],'packed.w[i]')+' }'
upper=re.sub(r'^.*return lanes.*$',vec,upper,flags=re.M)
packed=helper+add+upper+'static inline __attribute__((always_inline)) void lower_aot'+rest
# upper_aot uses AVX2, only called from the already feature-gated native functions.
packed=packed.replace('always_inline)) UpperOut upper_aot','always_inline,target("avx2"))) UpperOut upper_aot')
search=packed.replace(add,(OUT/'src/packed_add_search.inc').read_text())
# Static lane-aware lowering: preserve scalar constant propagation for VF0
# and single-lane writes; pack only genuinely parallel arithmetic.
smart=packed
pat=r'^(.*?)(\{const Reg128 packed=.*?return lanes\(.*?packed.w\[i\].*?\}\); \})$'
def choose(m):
 prefix,body=m.groups()
 # Recover scalar expression from the corresponding original opcode line.
 original_line=next(x for x in original.splitlines() if x.startswith(prefix+'return lanes('))
 scalar=original_line[len(prefix):]
 # t is the second vector source only in vector-vector forms.
 cond='__builtin_popcount(dest)>=2 && fs!=0'
 if 'exact_mul4(s, t)' in body or 'exact_add4(s, t)' in body or 'exact_sub4(s, t)' in body:cond+=' && ft!=0'
 return prefix+'{if('+cond+')'+body+scalar+'}'
smart,count=re.subn(pat,choose,smart,flags=re.M)
assert count==40 and changed==40, (count,changed)
pipeline=(OUT/'src/packed_commit.inc').read_text()+smart.replace('commit(r,out);','commit_packed(r,out);')
for name,inc in [('control',original),('search',search),('fast',packed),('smart',smart),('pipeline',pipeline)]:
 put(OUT/f'src/{name}.inc',inc)
 runtime='#include <immintrin.h>\n#ifdef P20_TRAIN\nextern \"C\" int __llvm_profile_write_file();\n#endif\n'+(source/'runtime/src/vu_micro.cpp').read_text()
 runtime=runtime.replace('void dump_vu0_stats() {','void dump_vu0_stats() {\n#ifdef P20_TRAIN\n std::fprintf(stderr, \"[p20-profile] write %d\\n\", __llvm_profile_write_file());\n#endif\n')
 put(OUT/f'src/{name}-runtime.cpp',runtime)
 overlay={'version':0,'case-sensitive':'false','roots':[{'type':'file','name':str(source/'generated/vu0/vu0_exact.inc'),'external-contents':str(OUT/f'src/{name}.inc')},{'type':'file','name':str(source/'runtime/src/vu_micro.cpp'),'external-contents':str(OUT/f'src/{name}-runtime.cpp')}]}
 put(OUT/f'src/{name}-overlay.json',json.dumps(overlay,indent=2))
print('packed expression sites',changed)
