"""VU0 EXPRESS F1 - genera las fuentes VX (V-A + V-B + V-C) como copias de laboratorio; no toca fast3/runtime.cpp ni pipeline_isor.inc.
V-A (pipeline): el envoltorio B1C 7A849 deja de hacer stmxcsr + escritura TLS por llamada; restaura el CSR de control del host cacheado.
    Ruta lenta noinline (= envoltorio original literal) para: inicializacion, revalidacion cada 4096 llamadas (CSR de control e hilo),
    modo diag (PS2_VU0_VXA=diag: comprobacion en CADA llamada) y modo seguro (PS2_VU0_VXA=0, o automatico tras cualquier discrepancia).
V-B (runtime): mode/avx2/cost::enabled resueltos una vez en globales no TLS (vx_init frio); cost::Scope solo se construye si PS2_COST.
V-C (runtime): contadores nativos acumulados desde el valor devuelto. Check/off/referencia/cache/interprete: literales."""
import pathlib
L = pathlib.Path(__file__).resolve().parent; O = L.parent
RT = O / 'claude/rescate/build/fast3/runtime.cpp'; PI = O / 'cache_hierro_f5/src/pipeline_isor.inc'
(L / 'src').mkdir(exist_ok=True)
def sub1(s, a, b):
    assert s.count(a) == 1, a[:80]; return s.replace(a, b)
r = RT.read_text(encoding='utf-8')
r = sub1(r, '#include <atomic>\n', '#include <atomic>\n#include <optional>\n')
old_try = r[r.index('bool try_vu0_native(std::uint32_t address){'):r.index('void run(int n, std::uint32_t address) {')]
assert 'static const char* mode=std::getenv("PS2_VU0_MODE")' in old_try
new_try = r'''// ---- VU0 EXPRESS F1, V-B: guardas globales (sin estaticas locales con guarda TLS en la ruta caliente) ----
static int g_vx_mode=-1;   // -1 sin resolver; 0 nativo no disponible (off / sin AVX2); 1 on; 2 check
static bool g_vx_cost=false;
__attribute__((noinline,cold)) static int vx_init(){
 g_vx_cost=cost::enabled();
 const char* mode=std::getenv("PS2_VU0_MODE");
 if(!mode||std::strcmp(mode,"off")==0){g_vx_mode=0;return 0;}
 if(std::strcmp(mode,"on")!=0&&std::strcmp(mode,"check")!=0){std::fprintf(stderr,"invalid PS2_VU0_MODE\n");std::abort();}
#ifdef PS2_VU0_AVX2
#ifdef _WIN32
 bool yes=IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE)!=0;
#else
 bool yes=__builtin_cpu_supports("avx2");
#endif
 std::fprintf(stderr,"[vu0] AVX2 availability %d; exact integer operations\n",yes);if(!yes){g_vx_mode=0;return 0;}
#endif
 g_vx_mode=std::strcmp(mode,"check")==0?2:1;std::fprintf(stderr,"[vu0] VX F1 V-B guardas globales, modo %d%c",g_vx_mode,10);return g_vx_mode;}
bool try_vu0_native(std::uint32_t address){
 int vm=g_vx_mode;if(__builtin_expect(vm<0,0))vm=vx_init();
 if(g_vu0_reference||vm==0)return false;
 const Vu0NativeImage* image=nullptr;
 {std::optional<cost::Scope> dispatch;if(__builtin_expect(g_vx_cost,0))dispatch.emplace(16);static const Vu0NativeImage* cached=nullptr;
 if(!g_vu0_cache_valid){cached=nullptr;for(unsigned i=0;i<g_vu0_image_count;++i)if(P50_IMAGE_MATCH(g_vu0_images[i].code)==0){cached=&g_vu0_images[i];break;}g_vu0_cache_valid=true;}
 image=cached;if(!image)return false;bool entry=false;for(unsigned i=0;i<image->count;++i)entry=entry||address==image->entries[i];if(!entry)return false;}
 std::uint64_t vx_steps;
 if(vm==2){
  const Cpu before=g_cpu;std::uint8_t mem_before[4096],mem_native[4096];std::memcpy(mem_before,g_vu0_mem,4096);
  const auto metrics=image->function(address);const Cpu after=g_cpu;std::memcpy(mem_native,g_vu0_mem,4096);
  g_cpu=before;std::memcpy(g_vu0_mem,mem_before,4096);g_vu0_reference=true;run(0,address);g_vu0_reference=false;
  if(std::memcmp(&g_cpu,&after,sizeof(Cpu))||std::memcmp(g_vu0_mem,mem_native,4096)||g_vu0_last.steps!=metrics.steps||g_vu0_last.ticks!=metrics.ticks||g_vu0_last.stalls!=metrics.stalls){
   std::fprintf(stderr,"[vu0-mismatch] entry %04X native steps %llu t %u stalls %u reference %llu t %u stalls %u\n",address,(unsigned long long)metrics.steps,metrics.ticks,metrics.stalls,(unsigned long long)g_vu0_last.steps,g_vu0_last.ticks,g_vu0_last.stalls);std::abort();}
  ++g_vu0_checked;g_cpu=after;std::memcpy(g_vu0_mem,mem_native,4096);g_vu0_last=metrics;vx_steps=metrics.steps;
 }else{const auto m=image->function(address);g_vu0_last=m;vx_steps=m.steps;}   // V-C
 ++g_vu0_native_calls;g_vu0_native_steps+=vx_steps;
#ifdef P40_ENTRY_COUNT
 {auto&cnt=g_p40_entry[static_cast<unsigned>(image-g_vu0_images)%8u][(address>>3)&511u];++cnt.calls;cnt.steps+=g_vu0_last.steps;}
#endif
 return true;
}

'''
r = r.replace(old_try, new_try)
r = sub1(r, 'void run(int n, std::uint32_t address) { cost::Scope scope(n == 0 ? 2 : 3);',
         'void run(int n, std::uint32_t address) { if(__builtin_expect(g_vx_mode<0,0))vx_init(); std::optional<cost::Scope> scope; if(__builtin_expect(g_vx_cost,0))scope.emplace(n == 0 ? 2 : 3);  // V-B')
(L / 'src/runtime_vx.cpp').write_text(r, encoding='utf-8')
p = PI.read_text(encoding='utf-8')
old_w = 'static VU0_NATIVE_TARGET Vu0Metrics vu0_b1c_7A849CC518A9087B(std::uint32_t entry){const unsigned h=_mm_getcsr();g_e02b_host_csr=h;_mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(h);return m;}'
new_w = r'''// ---- VU0 EXPRESS F1, V-A: CSR de host constante con revalidacion y ruta segura ----
static unsigned g_vxa_csr=0x1F80u,g_vxa_cnt=0,g_vxa_tid=0;static int g_vxa_mode=-1;   // -1 sin resolver; 0 seguro (original); 1 cache; 2 diag
static unsigned long long g_vxa_checks=0,g_vxa_mism=0,g_vxa_tmism=0;
static VU0_NATIVE_TARGET __attribute__((noinline)) Vu0Metrics vxa_slow(std::uint32_t entry){
 const unsigned h=_mm_getcsr();const unsigned tid=__readgsdword(0x48);
 if(g_vxa_mode<0){const char* v=std::getenv("PS2_VU0_VXA");g_vxa_mode=(v&&!std::strcmp(v,"0"))?0:((v&&!std::strcmp(v,"diag"))?2:1);g_vxa_csr=h&~0x3Fu;g_vxa_tid=tid;
  std::fprintf(stderr,"[vxa] modo %d csr %04X hilo %u%c",g_vxa_mode,g_vxa_csr,tid,10);}
 else if(g_vxa_mode>=1){++g_vxa_checks;
  if((h&~0x3Fu)!=g_vxa_csr||tid!=g_vxa_tid){if((h&~0x3Fu)!=g_vxa_csr)++g_vxa_mism;else ++g_vxa_tmism;
   if(g_vxa_mism+g_vxa_tmism<=8)std::fprintf(stderr,"[vxa] DISCREPANCIA csr %04X (cache %04X) hilo %u (cache %u) comprobacion %llu%c",h,g_vxa_csr,tid,g_vxa_tid,g_vxa_checks,10);
   if(g_vxa_mode==1){g_vxa_mode=0;std::fprintf(stderr,"[vxa] ruta segura activada%c",10);}}
  if(g_vxa_mode==2&&(g_vxa_checks&((1ull<<20)-1))==0)std::fprintf(stderr,"[vxa] diag comprobaciones %llu discrepancias_csr %llu discrepancias_hilo %llu%c",g_vxa_checks,g_vxa_mism,g_vxa_tmism,10);}
 g_e02b_host_csr=h;_mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(h);return m;}   // envoltorio B1C-R original
static VU0_NATIVE_TARGET Vu0Metrics vu0_b1c_7A849CC518A9087B(std::uint32_t entry){
 if(__builtin_expect(g_vxa_mode!=1,0)||__builtin_expect(((++g_vxa_cnt)&4095u)==0u,0))return vxa_slow(entry);
 _mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(g_vxa_csr);return m;}'''
p = sub1(p, old_w, new_w)
(L / 'src/pipeline_vx.inc').write_text(p, encoding='utf-8')
print('ok', len(r), len(p))
