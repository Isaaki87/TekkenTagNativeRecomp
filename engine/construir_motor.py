"""Build the isolated autonomous motor. Input guest sources must be this lab's regenerated outputs.
No historical object, library, profile, capture or savestate is accepted as an input.
"""
from pathlib import Path
import sys,json,os,subprocess,time,hashlib,shlex,argparse,concurrent.futures,threading
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import L,PACKAGE,DEPS,sha,write_json,tool_env,compiler,run,sources_hash
from cache_artifacts import artifact
from depfiles import parse_depfile
ap=argparse.ArgumentParser();ap.add_argument('--generacion',required=True);ap.add_argument('--variant',choices=['B5','train5','C5'],default='B5');ap.add_argument('--profile');ap.add_argument('--build-id');ap.add_argument('--reuse-build');a=ap.parse_args()
G=Path(a.generacion).resolve();assert G.is_relative_to(L/'generacion');S=PACKAGE/'fuentes/motor';B=L/'build'/a.variant;B.mkdir(parents=True,exist_ok=True)
if a.build_id:
 assert len(a.build_id)==16 and all(c in '0123456789abcdef' for c in a.build_id),'Invalid build identity'
 B=B/a.build_id;B.mkdir(exist_ok=True)
assert (G/'g2b/pipeline_g2b.inc').is_file(),'Complete native generation before compiling final motor'
if a.profile:
 PROF=Path(a.profile).resolve();assert PROF.is_relative_to(L) and PROF.is_file(),'Only new local profile allowed'
else:PROF=None
assert (a.variant=='C5')==bool(PROF),'C/C2 requires new local profile, B/train must not use one'
ENV=tool_env();CC=compiler();LLVM=CC.parent;CLANG_SHA=sha(CC)
common=['-DPS2_GPU','-O3','-DNDEBUG','-std=gnu++20','-D_DLL','-D_MT','-Xclang','--dependent-lib=msvcrt','-ffp-contract=off','-I'+str(S/'runtime/include'),'-I'+str(DEPS/'wgpu-windows/include')]
headerhash={str(p.relative_to(S)):sha(p) for p in S.rglob('*') if p.is_file() and p.suffix in ['.hpp','.h']}
tasks=[]; lock=threading.Lock();records=[]
def task(source,name,flags,component):tasks.append((Path(source),name,flags,component))
for p in sorted((S/'runtime/src').rglob('*.cpp')):
 flags=[]
 if p.relative_to(S/'runtime/src').as_posix()=='gs/queue.cpp':flags+=['-DPS2_WIN_QUEUE_WAKEUP=1','-DP45_VU_SPIN_US=20','-DP47_SPSC_FULLWAIT_FIX=1']
 if p.name=='vu_micro.cpp':
  flags=['-DPS2_VU0_AVX2','-DP40_REVERSE4_SHUFFLE=1','-DP40_DEAD_MAC=1','-DPS2_VU0_GENERATED="'+(G/'g2b/pipeline_g2b.inc').as_posix()+'"']
  if a.variant=='train5':flags+=['-fprofile-generate='+str(L/'pgo/raw')]
  elif PROF:flags+=['-fprofile-use='+str(PROF),'-Werror=profile-instr-out-of-date','-Werror=profile-instr-unprofiled']
 task(p,'runtime_'+str(p.relative_to(S/'runtime/src')).replace('/','_').replace('\\','_'),flags,'runtime')
# Embed the unchanged blit shader locally. It is generic source, never read from an old object.
blit=(S/'runtime/src/gs/gpu/blit.wgsl').read_text(encoding='utf-8');blitcpp=B/'blit_wgsl.cpp'
blitcpp.write_text('extern const char kBlitShader[];\nconst char kBlitShader[] = R"WGSL('+blit+')WGSL";\n',encoding='utf-8')
task(blitcpp,'blit_wgsl.cpp',[],'runtime')
task(S/'shaders/gs_wgsl.cpp','gs_wgsl.cpp',['-DPS2_GS_CONSTANT_ALPHA=1'],'runtime')
for p in sorted((G/'ee_transformado').glob('*.cpp')):
 task(p,'ee_'+p.name,['-I'+str(G/'ee_transformado'),'-DPS2_EE_E2_FASTFORWARD=1','-mavx2','-mfma','-Wno-unused-label','-Wno-unused-variable'],'game')
for p in sorted((G/'vu/vu1').glob('*.cpp')):task(p,'vu1_'+p.name,['-I'+str(G/'ee_transformado')],'game')
task(G/'vu/p61_vu1.cpp','p61_vu1.cpp',[],'game')
hostflags=['-DPS2_PROFILE','-DPS2_WINDOW','-I'+str(S/'host'),'-isystem',str(DEPS/'SDL2-2.30.0/include')]
for name in ['main.cpp','window.cpp','profile_win.cpp']:
 flags=hostflags.copy()
 if name=='window.cpp':flags+=['-DPS2_DIAG_ASYNC_LOG=1','-DP57_TRACE=1','-DP59_PACER=1','-DP61_VU1_EXTRA=1']
 if name=='window.cpp' and a.variant=='train5':flags+=['-DTTNR_PGO_FLUSH=1']
 task(S/'host'/name,'host_'+name,flags,'host')
if a.variant=='train5':task(S/'host/training_profile.cpp','host_training_profile.cpp',[], 'host')
def one(t):
 src,name,flags,component=t;out=B/(name+'.obj');dep=B/(name+'.d');stamp=B/(name+'.json');log=B/(name+'.log')
 args=[str(CC),*common,*flags,'-ffile-prefix-map='+str(L)+'=/ttnr','-MMD','-MF',str(dep),'-o',str(out),'-c',os.path.relpath(src,L)]
 inp={'source':sha(src),'headers':headerhash,'args':args,'compiler':CLANG_SHA,'sdk':{k:ENV.get(k) for k in ['WindowsSDKVersion','VCToolsVersion','UniversalCRTSdkDir']}}
 if name=='runtime_vu_micro.cpp':
  inp['generated']=sha(G/'g2b/pipeline_g2b.inc')
  if PROF:inp['profile']=sha(PROF)
 key=hashlib.sha256(json.dumps(inp,sort_keys=True).encode()).hexdigest();cached=False
 # B is this operation's freshly rebuilt autonomous control, not a historical object input.
 # Reuse only exactly matching non-profile TUs to keep A/B/C non-VU code byte-identical.
 if (a.variant!='B5' or a.reuse_build) and not stamp.exists():
  reuse=Path(a.reuse_build).resolve() if a.reuse_build else L/'build/B5'
  assert reuse.is_relative_to(L/'build'),'Reuse is restricted to this installation freshly built objects'
  origin=reuse/(name+'.json')
  if origin.exists():
   try:
    old=json.loads(origin.read_text());assert Path(old['object']).resolve().is_relative_to(reuse) and Path(old['object']).is_file() and origin.with_suffix('.d').is_file()
    oa=old['args'];probe=dict(inp);probe['args']=oa
   except (OSError,ValueError,KeyError,AssertionError):old=None
   def semantic(cmd):
    cmd=cmd.copy()
    for flag in ['-o','-MF']:cmd[cmd.index(flag)+1]='<output>'
    return cmd
   if old and semantic(oa)==semantic(args) and old['key']==hashlib.sha256(json.dumps(probe,sort_keys=True).encode()).hexdigest() and sha(old['object'])==old['sha256'] and sha(origin.with_suffix('.d'))==old['dependency_file_sha256']:
    import shutil
    shutil.copyfile(old['object'],out);shutil.copyfile(origin.with_suffix('.d'),dep)
    inherited={**old,'args':args,'key':key,'object':str(out),'reused_from_fresh_B':old['object']}
    write_json(stamp,inherited)
 if stamp.exists() and out.exists() and dep.exists():
  try:
   old=json.loads(stamp.read_text());cached=bool(old.get('dependencies')) and old['key']==key and old['sha256']==sha(out) and old['dependency_file_sha256']==sha(dep)
   if cached:
    for path,h in old['dependencies'].items():
     if not Path(path).is_file() or sha(path)!=h:cached=False;break
  except Exception:cached=False
 if cached:r=old;r['cache_reused']=True
 else:
  start=time.perf_counter()
  # Preserve each prior local log before replacing it; never overwrite historical artifacts.
  if log.exists():log.rename(log.with_name(log.name+'.previous-'+str(time.time_ns())))
  with log.open('w',encoding='utf-8') as f:
   f.write(subprocess.list2cmdline(args)+'\n');f.flush();p=subprocess.run(args,env=ENV,cwd=L,stdout=f,stderr=subprocess.STDOUT)
   f.write(f'\nRETURN_CODE={p.returncode}\nDURATION_SECONDS={time.perf_counter()-start}\n')
  if p.returncode:raise RuntimeError('Compilation failed: '+str(log))
  ds=parse_depfile(dep,L)
  r={'source':str(src),'object':str(out),'component':component,'args':args,'key':key,'sha256':sha(out),'dependency_file_sha256':sha(dep),'dependencies':ds,'seconds':time.perf_counter()-start,'cache_reused':False}
  write_json(stamp,r)
 with lock:records.append(r);print('OBJ',len(records),'/',len(tasks),name,'CACHE' if cached else round(r['seconds'],2),flush=True)
 return r
start=time.perf_counter()
with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:list(pool.map(one,tasks))
runtime=[r['object'] for r in records if r['component']=='runtime'];game=[r['object'] for r in records if r['component']=='game']
for component,objects in [('runtime',runtime),('game',game)]:
 lib=B/('ps2'+component+'.lib');rsp=B/(component+'.rsp');rsp.write_text('\n'.join('"'+x+'"' for x in sorted(objects)),encoding='utf-8')
 artifact(B/(component+'-archive-cache.json'),{'tool':sha(LLVM/'llvm-ar.exe'),'objects':{x:sha(x) for x in sorted(objects)},'flags':'rcs'},[lib],lambda tmp:run([LLVM/'llvm-ar.exe','rcs',tmp[0],'@'+str(rsp)],'archive-'+a.variant+'-'+component,ENV))
out=B/'bin';out.mkdir(exist_ok=True)
# Explicitly link the generated VU1 table before the archive: historical weak registration must not suppress it.
table=B/'vu1_vu1_table.cpp.obj'
args=[CC,'-nostartfiles','-nostdlib','-O3','-DNDEBUG','-D_DLL','-D_MT','-Xclang','--dependent-lib=msvcrt','-fuse-ld=lld','-Xlinker','/subsystem:console','-Xlinker','/MAP:'+str(B/'TekkenTag.map'),*[B/('host_'+n+'.obj') for n in ['main.cpp','window.cpp','profile_win.cpp']],table,B/'p61_vu1.cpp.obj',B/'ps2game.lib',B/'ps2runtime.lib',DEPS/'SDL2-2.30.0/lib/x64/SDL2.lib',DEPS/'wgpu-windows/lib/wgpu_native.dll.lib','-o',out/'TekkenTag.exe']
if a.variant=='train5':args.insert(args.index(table),B/'host_training_profile.cpp.obj')
if a.variant=='train5':args+=['-fprofile-generate='+str(L/'pgo/raw')]
args += ['-l'+x for x in ['kernel32','user32','gdi32','winspool','shell32','ole32','oleaut32','uuid','comdlg32','advapi32','oldnames']]
def link_pending(tmp):
 cmd=args.copy();cmd[cmd.index('-o')+1]=tmp[0]
 cmd[cmd.index('/MAP:'+str(B/'TekkenTag.map'))]='/MAP:'+str(tmp[1])
 run(cmd,'link-'+a.variant,ENV)
link_inputs={'args':list(map(str,args)),'tools':{str(p):sha(p) for p in [CC,LLVM/'lld-link.exe']},'inputs':{str(x):sha(x) for x in args if isinstance(x,Path) and x.is_file() and x!=CC}}
artifact(B/'link-cache.json',link_inputs,[out/'TekkenTag.exe',B/'TekkenTag.map'],link_pending)
for p in [DEPS/'SDL2-2.30.0/lib/x64/SDL2.dll',DEPS/'wgpu-windows/lib/wgpu_native.dll']:shutil=__import__('shutil');shutil.copyfile(p,out/p.name)
write_json(B/'manifest.json',{'variant':a.variant,'objects':records,'executable_sha256':sha(out/'TekkenTag.exe'),'wall_seconds':time.perf_counter()-start,'profile':str(PROF) if PROF else None,'compiler_sha256':CLANG_SHA,'sdk':{k:ENV.get(k) for k in ['WindowsSDKVersion','VCToolsVersion','VCINSTALLDIR','WindowsSdkDir']}})
print('BUILT',out/'TekkenTag.exe',sha(out/'TekkenTag.exe'),flush=True)
