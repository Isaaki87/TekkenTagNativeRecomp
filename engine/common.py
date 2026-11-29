from pathlib import Path
import subprocess,json,hashlib,os,time,ctypes,threading,shutil
PACKAGE=Path(__file__).resolve().parent
if not os.environ.get('TTNR_WORKSPACE') or not os.environ.get('TTNR_DEPS'):raise RuntimeError('Explicit workspace and dependency folders required / Se requieren carpetas de datos y dependencias explicitas')
L=Path(os.environ['TTNR_WORKSPACE']).resolve();L.mkdir(parents=True,exist_ok=True)
H=PACKAGE/'herramientas'
DEPS=Path(os.environ['TTNR_DEPS']).resolve()
def sha(p):
 h=hashlib.sha256()
 with Path(p).open('rb') as f:
  for b in iter(lambda:f.read(1<<20),b''):h.update(b)
 return h.hexdigest()
def write_json(p,obj):
 p=Path(p);p.parent.mkdir(parents=True,exist_ok=True);tmp=p.with_name(p.name+'.tmp')
 tmp.write_text(json.dumps(obj,indent=2),encoding='utf-8');os.replace(tmp,p)
def tool_env():
 vswhere=Path(os.environ.get('ProgramFiles(x86)',r'C:\Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
 q=subprocess.run([str(vswhere),'-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-property','installationPath'],capture_output=True,text=True,check=True)
 vs=q.stdout.strip();assert vs,'Missing C++ BuildTools; no automatic installation'
 script=L/'env_query.cmd'
 script.write_text('@echo off\ncall "'+str(Path(vs)/'VC/Auxiliary/Build/vcvars64.bat')+'" >nul\nif errorlevel 1 exit /b 1\nset\n',encoding='utf-8')
 r=subprocess.run(['cmd.exe','/d','/c',str(script)],capture_output=True,text=True)
 if r.returncode:raise RuntimeError('vcvars64 failed: '+r.stderr[:1000])
 env=os.environ.copy()
 for line in r.stdout.splitlines():
  if '=' in line:
   k,v=line.split('=',1)
   if k:env[k]=v
 for k in list(env):
  if k.startswith(('PS2_','LLVM_PROFILE')):env.pop(k)
 return env
def compiler():return Path(os.environ.get('ProgramFiles',r'C:\Program Files'))/'LLVM/bin/clang++.exe'
def run(args,name,env=None,cwd=None,timeout=900):
 logs=L/'registros';logs.mkdir(exist_ok=True);tag=name
 if (logs/(tag+'.log')).exists():tag=name+'-'+str(time.time_ns())
 f=logs/(tag+'.log')
 start=time.perf_counter(); peak=0;cpu=0.0
 with f.open('w',encoding='utf-8') as out:
  out.write('COMMAND '+subprocess.list2cmdline(list(map(str,args)))+'\nCWD '+str(cwd or L)+'\n');out.flush()
  p=subprocess.Popen(list(map(str,args)),cwd=cwd or L,env=env,stdout=out,stderr=subprocess.STDOUT)
  # External root-process metrics, not CPU-exclusive subsystem attribution.
  class PMC(ctypes.Structure):
   _fields_=[('cb',ctypes.c_ulong),('PageFaultCount',ctypes.c_ulong)]+[(x,ctypes.c_size_t) for x in ['PeakWorkingSetSize','WorkingSetSize','QuotaPeakPagedPoolUsage','QuotaPagedPoolUsage','QuotaPeakNonPagedPoolUsage','QuotaNonPagedPoolUsage','PagefileUsage','PeakPagefileUsage']]
  mem=PMC();mem.cb=ctypes.sizeof(mem);k=ctypes.WinDLL('kernel32');ps=ctypes.WinDLL('psapi')
  ps.GetProcessMemoryInfo.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_ulong]
  k.GetProcessTimes.argtypes=[ctypes.c_void_p]+[ctypes.c_void_p]*4
  while True:
   if ps.GetProcessMemoryInfo(int(p._handle),ctypes.byref(mem),mem.cb):peak=max(peak,mem.PeakWorkingSetSize)
   ts=[ctypes.c_ulonglong() for _ in range(4)]
   if k.GetProcessTimes(int(p._handle),*[ctypes.byref(t) for t in ts]):cpu=(ts[2].value+ts[3].value)/1e7
   if p.poll() is not None:break
   if time.perf_counter()-start>timeout:
    p.terminate();p.wait();raise RuntimeError('Timeout of own process: '+name)
   time.sleep(.25)
  elapsed=time.perf_counter()-start
  result={'name':name,'args':list(map(str,args)),'cwd':str(cwd or L),'returncode':p.returncode,'seconds':elapsed,'root_process_cpu_seconds':cpu,'root_process_peak_working_set':peak,'metrics_limit':'root process only; child compiler CPU/memory not included','log':str(f)}
  out.write('\nRESULT '+json.dumps(result)+'\n')
 write_json(logs/(tag+'.json'),result);print(name,'rc',p.returncode,'seconds',round(elapsed,2),flush=True)
 if p.returncode:raise RuntimeError(name+' failed; '+str(f))
 return result
def sources_hash(base):
 return {str(p.relative_to(base)).replace('\\','/'):sha(p) for p in sorted(Path(base).rglob('*')) if p.is_file() and '__pycache__' not in p.parts and (p.suffix in ['.cpp','.hpp','.h','.py','.inc','.wgsl','.cmake','.patch','.in','.sh'] or p.name=='CMakeLists.txt')}
