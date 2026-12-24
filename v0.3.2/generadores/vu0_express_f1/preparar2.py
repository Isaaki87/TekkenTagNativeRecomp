"""VU0 EXPRESS F2 - V-A exacta (sin riesgo entre revalidaciones). Genera src/pipeline_vx2.inc desde pipeline_isor.inc (solo lectura).
Ruta por defecto (modo 1, exacta por construccion): stmxcsr en CADA llamada (el CSR real del host se restaura literal, flags incluidos);
solo se omite la escritura TLS de g_e02b_host_csr cuando la clave global (tid<<32 | h, h COMPLETO con flags) demuestra que TLS(hilo) == h:
  * la clave solo la publica vxa_slow DESPUES de escribir TLS(hilo)=h (cualquier llamada lenta la republica o la invalida);
  * un destructor thread_local (armado en la ruta lenta) invalida la clave del hilo al salir, antes de que su TID pueda reutilizarse;
  * por tanto clave == (tid,h) => la ultima escritura TLS de ese hilo vivo fue h (F2 v1 exigia h==0x1F80: el diag mostro flags pegajosos en h, ruta rapida casi nula);
  * carga/almacen de 64 bits atomicos (relajados): no hay clave rota entre hilos.
Modos PS2_VU0_VXA: (sin definir)/1 exacta; 0 envoltorio original; diag = exacta comprobando el invariante en cada llamada;
cache = V-A de F1 (CSR cacheado, revalidacion 4096) EXPERIMENTAL, desactivada por defecto."""
import pathlib
L = pathlib.Path(__file__).resolve().parent; O = L.parent
PI = O / 'cache_hierro_f5/src/pipeline_isor.inc'
p = PI.read_text(encoding='utf-8')
old_w = 'static VU0_NATIVE_TARGET Vu0Metrics vu0_b1c_7A849CC518A9087B(std::uint32_t entry){const unsigned h=_mm_getcsr();g_e02b_host_csr=h;_mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(h);return m;}'
assert p.count(old_w) == 1 and p.count('g_e02b_host_csr=') == 1
new_w = r'''// ---- VU0 EXPRESS F2, V-A exacta: stmxcsr por llamada; escritura TLS omitida solo si la clave prueba TLS(hilo)==h ----
static unsigned long long g_vxa_key=0;   // (tid<<32)|h publicado por vxa_slow; 0 = invalida
static int g_vxa_mode=-1;                // -1 sin resolver; 0 original; 1 exacta; 2 diag (exacta comprobada); 3 cache (experimental F1)
static unsigned g_vxa_csr=0x1F80u,g_vxa_cnt=0,g_vxa_tid=0;
static unsigned long long g_vxa_checks=0,g_vxa_fast=0,g_vxa_viol=0,g_vxa_mism=0;
struct VxaGuard{unsigned tid=0;~VxaGuard(){unsigned long long k=__atomic_load_n(&g_vxa_key,__ATOMIC_RELAXED);   // salida del hilo: invalidar su clave antes de que su TID pueda reutilizarse
 while((unsigned)(k>>32)==tid&&tid&&!__atomic_compare_exchange_n(&g_vxa_key,&k,0ull,false,__ATOMIC_RELAXED,__ATOMIC_RELAXED)){}}};
static thread_local VxaGuard g_vxa_guard;
static VU0_NATIVE_TARGET __attribute__((noinline)) Vu0Metrics vxa_slow(std::uint32_t entry){
 const unsigned h=_mm_getcsr();const unsigned tid=__readgsdword(0x48);const unsigned long long k=((unsigned long long)tid<<32)|h;
 if(g_vxa_mode<0){const char* v=std::getenv("PS2_VU0_VXA");
  g_vxa_mode=!v||!std::strcmp(v,"1")?1:!std::strcmp(v,"0")?0:!std::strcmp(v,"diag")?2:!std::strcmp(v,"cache")?3:-2;
  if(g_vxa_mode==-2){std::fprintf(stderr,"invalid PS2_VU0_VXA%c",10);std::abort();}
  g_vxa_csr=h&~0x3Fu;g_vxa_tid=tid;std::fprintf(stderr,"[vxa2] modo %d csr %04X hilo %u%c",g_vxa_mode,h,tid,10);}
 else if(g_vxa_mode==2){++g_vxa_checks;   // diag: la ruta rapida se habria tomado? entonces TLS(hilo) debe ser h
  if(k==__atomic_load_n(&g_vxa_key,__ATOMIC_RELAXED)){++g_vxa_fast;if(g_e02b_host_csr!=h){++g_vxa_viol;if(g_vxa_viol<=8)std::fprintf(stderr,"[vxa2] VIOLACION tls %04X h %04X%c",g_e02b_host_csr,h,10);}}
  if((g_vxa_checks&((1ull<<20)-1))==0)std::fprintf(stderr,"[vxa2] diag comprobaciones %llu ruta_rapida %llu violaciones %llu csr_distinto_1F80 %llu%c",g_vxa_checks,g_vxa_fast,g_vxa_viol,g_vxa_mism,10);}
 else if(g_vxa_mode==3){if((h&~0x3Fu)!=g_vxa_csr||tid!=g_vxa_tid){std::fprintf(stderr,"[vxa2] cache: discrepancia, ruta segura%c",10);g_vxa_mode=0;}}
 if(h!=0x1F80u)++g_vxa_mism;
 g_e02b_host_csr=h;g_vxa_guard.tid=tid;__atomic_store_n(&g_vxa_key,g_vxa_mode==1||g_vxa_mode==2?k:0ull,__ATOMIC_RELAXED);   // publicar SOLO tras escribir TLS y armar la guarda de salida
 _mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(h);return m;}   // envoltorio B1C-R original
static VU0_NATIVE_TARGET Vu0Metrics vu0_b1c_7A849CC518A9087B(std::uint32_t entry){
 if(__builtin_expect(g_vxa_mode==1,1)){const unsigned h=_mm_getcsr();
  if(__builtin_expect((((unsigned long long)__readgsdword(0x48)<<32)|h)==__atomic_load_n(&g_vxa_key,__ATOMIC_RELAXED),1)){
   _mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(h);return m;}}
 else if(g_vxa_mode==3&&__builtin_expect(((++g_vxa_cnt)&4095u)!=0u,1)){
  _mm_setcsr(kE02bMode);const Vu0Metrics m=vu0_b1c_7A849CC518A9087B_f4_inner(entry);_mm_setcsr(g_vxa_csr);return m;}
 return vxa_slow(entry);}'''
p = p.replace(old_w, new_w)
(L / 'src/pipeline_vx2.inc').write_text(p, encoding='utf-8')
print('ok', len(p))
