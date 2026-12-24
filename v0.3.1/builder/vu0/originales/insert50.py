# Phase50 (candidate C50): keep the phase49 basic AOT of VU0 image 485CC1C0F513796D but make the IR that the PGO use pass
# hashes for try_vu0_native and run IDENTICAL to F47 (diagnosis: outputs/phase50/diag, logs/diagnosis50.log):
#  (1) image table back to ONE row (7A849CC518A9087B, its 4 entries, count 1) so GlobalOpt/IPSCCP fold `cached` and the
#      image fields to constants exactly as in F47 (direct call, constant entry loop, no indirect call site). The row's
#      function becomes p50_dispatch (noinline): variant 0 -> the unchanged 7A849 dispatcher, variant 1 -> 485CC dispatcher.
#      The lookup's memcmp call is replaced (same call/compare shape) by P50_IMAGE_MATCH -> p50_image_match (noinline),
#      which returns 0 when the resident code is 7A849 (variant 0) or 485CC (variant 1). Entry 1872 is native only for
#      7A849; for 485CC any entry outside {592,0,3120} runs the interpreter (run(0,..) with g_vu0_reference, the same path
#      check mode uses as reference) -> same result as the phase49 fallback.
#  (2) the 485CC code calls private verbatim copies p50_commit_485 / p50_set_flags_485 / p50_mac_flags_485 instead of
#      commit (whose only other caller is run: 1536 extra call sites removed the single-caller inline of commit into run).
#      The copies are extracted programmatically from pipeline-runtime.cpp (identity asserted).
# pipeline-runtime.cpp: only the memcmp in the lookup line becomes P50_IMAGE_MATCH(...) with a default definition equal to
# the old expression. Deterministic; CRLF preserved; every other byte asserted unchanged.
import re
from pathlib import Path
R = Path(r'@TTNR_SANDBOX@'); D = R / 'work/tekken-phase40-vu0diag/diagnostic/phase40-vu0'
FI, FR = D / 'pipeline.inc', D / 'pipeline-runtime.cpp'
rd = lambda p: (lambda t: (assert_crlf(t), t.replace('\r\n', '\n'))[1])(p.read_bytes().decode())
def assert_crlf(t): assert '\r\n' in t and t.count('\n') == t.count('\r\n')
s, rt = rd(FI), rd(FR)
# --- private copies of commit / set_flags / mac_flags (verbatim bodies, renamed)
def func(name, sig):
    a = rt.index(sig); b = rt.index('\n}\n', a) + 3; return rt[a:b]
mf = func('mac_flags', 'std::uint32_t mac_flags(const Reg128 &v, unsigned dest) {')
sf = func('set_flags', 'void set_flags(Vu0Regs &r, const Reg128 &v, unsigned dest) {')
cm = func('commit', 'void commit(Vu0Regs &r, const UpperOut &o) {')
assert rt.count('mac_flags(') == 2 and sf.count('mac_flags(v, dest)') == 1 and cm.count('set_flags(r, o.value, o.dest)') == 1
copies = ('// phase50: private verbatim copies for the 485CC AOT code (keeps commit/set_flags/mac_flags call graph = F47)\n'
          'static ' + mf.replace('mac_flags(', 'p50_mac_flags_485(', 1) +
          'static ' + sf.replace('void set_flags(', 'void p50_set_flags_485(', 1).replace('mac_flags(v, dest)', 'p50_mac_flags_485(v, dest)') +
          'static ' + cm.replace('void commit(', 'void p50_commit_485(', 1).replace('set_flags(r, o.value, o.dest)', 'p50_set_flags_485(r, o.value, o.dest)'))
# --- 485CC block: commit(r,out) -> p50_commit_485(r,out)
a = s.index('static const std::uint8_t vu0_code_485CC1C0F513796D'); b = s.index('static const Vu0NativeImage g_vu0_images[]={')
blk = s[a:b]; n = blk.count(';commit(r,out);'); assert n == 1536 and len(re.findall(r'(?<![A-Za-z_0-9.])commit\(', blk)) == n
blk2 = blk.replace(';commit(r,out);', ';p50_commit_485(r,out);')
glue = ('static int g_p50_variant=0;\n'
        '__attribute__((noinline)) static int p50_image_match(const std::uint8_t* code) noexcept {if(std::memcmp(g_vu0_code,code,4096)==0){g_p50_variant=0;return 0;}'
        'if(std::memcmp(g_vu0_code,vu0_code_485CC1C0F513796D,4096)==0){g_p50_variant=1;return 0;}return 1;}\n'
        '#define P50_IMAGE_MATCH(code) p50_image_match(code)\n'
        'extern bool g_vu0_reference;\nvoid run(int n,std::uint32_t address);\n'
        'static VU0_NATIVE_TARGET __attribute__((noinline)) Vu0Metrics p50_dispatch(std::uint32_t entry){if(g_p50_variant==0){[[clang::noinline]] return vu0_native_7A849CC518A9087B(entry);}'
        'for(unsigned i=0;i<3u;++i)if(entry==vu0_entries_485CC1C0F513796D[i]){[[clang::noinline]] return vu0_native_485CC1C0F513796D(entry);}'
        'g_vu0_reference=true;run(0,entry);g_vu0_reference=false;return g_vu0_last;}\n')
old_tab = ('static const Vu0NativeImage g_vu0_images[]={\n{vu0_code_7A849CC518A9087B,vu0_native_7A849CC518A9087B,vu0_entries_7A849CC518A9087B,4},\n'
           '{vu0_code_485CC1C0F513796D,vu0_native_485CC1C0F513796D,vu0_entries_485CC1C0F513796D,3},\n};\n')
new_tab = 'static const Vu0NativeImage g_vu0_images[]={\n{vu0_code_7A849CC518A9087B,p50_dispatch,vu0_entries_7A849CC518A9087B,4},\n};\n'
assert s.count(old_tab) == 1 and s.count('static constexpr unsigned g_vu0_image_count=2;') == 1 and 'p50_' not in s
s2 = s.replace(blk, copies + blk2 + glue, 1).replace(old_tab, new_tab).replace('g_vu0_image_count=2;', 'g_vu0_image_count=1;')
# reverse check: undo every change and get the C49 bytes back
assert s2.replace(copies, '', 1).replace(glue, '', 1).replace(';p50_commit_485(r,out);', ';commit(r,out);').replace(new_tab, old_tab).replace('g_vu0_image_count=1;', 'g_vu0_image_count=2;') == s
# --- runtime: lookup memcmp -> P50_IMAGE_MATCH
lk = 'if(std::memcmp(g_vu0_code,g_vu0_images[i].code,4096)==0){cached=&g_vu0_images[i];break;}'
inc = '#ifdef PS2_VU0_GENERATED\n#include PS2_VU0_GENERATED\n'
dflt = '#ifndef P50_IMAGE_MATCH\n#define P50_IMAGE_MATCH(code) std::memcmp(g_vu0_code,(code),4096)\n#endif\n'
assert rt.count(lk) == 1 and rt.count(inc) == 1 and 'P50_' not in rt
anchor = 'bool g_vu0_reference=false;\n'; assert rt.count(anchor) == 1 and rt.index(anchor) > rt.index(inc)
rt2 = rt.replace(lk, 'if(P50_IMAGE_MATCH(g_vu0_images[i].code)==0){cached=&g_vu0_images[i];break;}').replace(anchor, dflt + anchor)
assert rt2.replace(dflt, '', 1).replace('if(P50_IMAGE_MATCH(g_vu0_images[i].code)==0)', 'if(std::memcmp(g_vu0_code,g_vu0_images[i].code,4096)==0)') == rt
FI.write_bytes(s2.replace('\n', '\r\n').encode()); FR.write_bytes(rt2.replace('\n', '\r\n').encode())
print('copies', len(copies), 'commit calls replaced', n, 'glue', len(glue)); print(copies)
