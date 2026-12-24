#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <thread>
#include <map>
#include <set>
#include <cstdio>
#include "profile.hpp"
#include "ps2/system.hpp"
namespace { HANDLE target; std::thread worker; std::atomic<bool> stop{false}, armed{false}; std::map<unsigned long long,unsigned> hits; }
void start_profile(std::uint64_t from) {
 DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&target,THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT,FALSE,0);
 auto prev=ps2::g_options.on_vblank;
 ps2::g_options.on_vblank=[prev,from] { if(ps2::frame_count()>=from) armed=true; if(prev)prev(); };
 worker=std::thread([]{while(!stop){ Sleep(2); if(!armed)continue; CONTEXT c{}; c.ContextFlags=CONTEXT_CONTROL; if(SuspendThread(target)==DWORD(-1))continue; bool ok=GetThreadContext(target,&c); ResumeThread(target); if(ok)++hits[c.Rip]; }});
}
void write_profile(const char* path){stop=true;worker.join();CloseHandle(target);auto f=std::fopen(path,"w");if(!f)return;std::fprintf(f,"# base %llx sampling wall-time emulation-thread only\n",(unsigned long long)GetModuleHandle(nullptr));std::set<void*> modules;for(auto [pc,n]:hits){MEMORY_BASIC_INFORMATION mi{};if(VirtualQuery((void*)pc,&mi,sizeof mi)&&modules.insert(mi.AllocationBase).second){char path[MAX_PATH]{};GetModuleFileNameA((HMODULE)mi.AllocationBase,path,MAX_PATH);std::fprintf(f,"#module %llx %s\n",(unsigned long long)mi.AllocationBase,path);}}for(auto [pc,n]:hits)std::fprintf(f,"%llx %u\n",pc,n);std::fclose(f);}
