#pragma once
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdio>
namespace ps2::cost {
inline bool enabled(){static bool b=std::getenv("PS2_COST")!=nullptr;return b;}
inline std::atomic<long long> presents{0};
inline std::atomic<long long> ns[17]{},calls[17]{};
inline const char* names[]={"EE-dispatch-runtime","IOP-sync","VU0-exact","VU1-entry","IOP-execute","IOP-HLE","GIF-GS","DMAC","VIF","GPU-submit-CPU","GPU-poll-wait","GPU-present-CPU","SW-raster","SPU2-audio","host-present","host-pace","VU0-dispatch"};
struct Scope;inline thread_local Scope* top=nullptr;
struct Scope{bool active;int id;Scope* parent;long long children=0;std::chrono::steady_clock::time_point start;Scope(int i):active(enabled()),id(i){if(active){parent=top;top=this;start=std::chrono::steady_clock::now();}}~Scope(){if(active){auto dt=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();ns[id].fetch_add(dt-children,std::memory_order_relaxed);calls[id].fetch_add(1,std::memory_order_relaxed);top=parent;if(parent)parent->children+=dt;}}};
inline void boundary(bool begin){static long long a[17]{},b[17]{};if(!enabled())return;for(int i=0;i<17;++i){if(begin){a[i]=ns[i].load();b[i]=calls[i].load();}else std::fprintf(stderr,"[cost] %s exclusive-ms %.3f calls %lld\n",names[i],(ns[i].load()-a[i])/1e6,calls[i].load()-b[i]);}}
}
