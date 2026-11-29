"""ENSAMBLAJE: native Windows implementation of the copied GENESIS-II stage/cache contract.
Sources: literal genesis2.py retained alongside this implementation. No WSL or historical guest input.
"""
from pathlib import Path
import argparse,json,os,sys,shutil,subprocess,time,hashlib,inspect
sys.path.insert(0,str(Path(__file__).resolve().parent))
from common import L,H,DEPS,sha,write_json,run,tool_env,compiler,sources_hash
CAT=json.loads((H/'genesis/catalogo.json').read_text(encoding='utf-8'))
ap=argparse.ArgumentParser();ap.add_argument('--iso',required=True);ap.add_argument('--trabajo',required=True);ap.add_argument('--hasta',default='g2b',choices=['tools','explora','captura','g2b']);a=ap.parse_args()
W=Path(a.trabajo).resolve();ISO=Path(a.iso).resolve();assert W.is_relative_to(L) and W!=L
W.mkdir(parents=True,exist_ok=True);ENV=tool_env();ENV['PS2_BACKEND']='vulkan'
U=H/'genesis/upstream_e026b97';BASE=H/'genesis/raiz_a6189b9'; stages={};total=time.perf_counter()
def py(args,tag):return run([sys.executable,'-I',*args],tag,ENV)
def files(paths):
 out={}
 for rel in paths:
  p=W/rel
  for f in ([p] if p.is_file() else sorted(p.rglob('*'))):
   if f.is_file():out[str(f.relative_to(W)).replace('\\','/')]=sha(f)
 return out
def stage(name,inputs,outputs,fn):
 stamp=W/'etapas'/(name+'.json');key=hashlib.sha256(json.dumps({'format':'ensamblaje-win-v2','implementation':hashlib.sha256(inspect.getsource(fn).encode()).hexdigest(),'common':sha(Path(__file__).with_name('common.py')),'catalog':sha(H/'genesis/catalogo.json'),'inputs':inputs},sort_keys=True).encode()).hexdigest()
 if stamp.exists():
  try:
   old=json.loads(stamp.read_text());assert old['key']==key and old['outputs']==files(outputs)
   stages[name]=old;print(name,'CACHE VALID',flush=True);return
  except Exception as ex:print(name,'INVALIDATED',str(ex),flush=True)
 # Only own outputs under the explicit lab work tree; invalid outputs are preserved for review.
 for rel in outputs:
  p=W/rel
  if p.exists():
   assert p.resolve().is_relative_to(W)
   p.rename(p.with_name(p.name+'.invalid-'+str(time.time_ns())))
 t=time.perf_counter();info=fn() or {};record={'key':key,'inputs':inputs,'outputs':files(outputs),'info':info,'seconds':time.perf_counter()-t}
 write_json(stamp,record);stages[name]=record
 write_json(W/'manifiesto.json',{'format':'ensamblaje-win-v2','stages':stages,'elapsed_seconds':time.perf_counter()-total})
 print(name,'DONE',round(record['seconds'],2),flush=True)
def iso():
 assert ISO.stat().st_size==CAT['iso']['bytes'] and sha(ISO)==CAT['iso']['sha256'],'Incompatible ISO'
 return {'sha256':CAT['iso']['sha256']}
def elf():
 for name in ['SYSTEM.CNF',CAT['elf']['nombre']]:py([U/'scripts/disc.py','extract',ISO,W/'disc',name],'extract-'+name.replace('.','_'))
 assert sha(W/'disc'/CAT['elf']['nombre'])==CAT['elf']['sha256']
def tools():
 out=W/'tools';out.mkdir()
 args=[compiler(),'-std=c++20','-O3','-DNDEBUG','-D_CRT_SECURE_NO_WARNINGS']
 src=['main.cpp','elf.cpp','r5900.cpp','analysis.cpp','codegen.cpp','snr2.cpp']
 run([*args,'-I'+str(U/'runtime/include'),*[U/'recomp'/f for f in src],'-o',out/'eerecomp.exe'],'build-eerecomp',ENV)
 for tag,root in [('vurecomp',U),('vurecomp_raiz',BASE)]:run([*args,'-I'+str(root/'runtime/include'),root/'recomp/vurecomp.cpp','-o',out/(tag+'.exe')],'build-'+tag,ENV)
def ee0():
 (W/'entries0.txt').write_text('');run([W/'tools/eerecomp.exe',W/'disc'/CAT['elf']['nombre'],'--entries',W/'entries0.txt','--out',W/'ee0','--stats'],'generate-ee0',ENV)
def sync_gen(rel):
 dst=W/'rt/gen'
 if dst.exists() and {p.name for p in dst.iterdir()}!={p.name for p in (W/rel).iterdir()}:dst.rename(dst.with_name('gen.previous-'+str(time.time_ns())))
 dst.mkdir(parents=True,exist_ok=True)
 for p in (W/rel).iterdir():
  q=dst/p.name
  if not q.exists() or sha(q)!=sha(p):shutil.copyfile(p,q)
def build_rt(tag):
 if not (W/'rt/src').exists():py([H/'preparar_runtime_g2.py',W/'rt/src'],'prepare-explorer-source')
 if not (W/'rt/build/build.ninja').exists():
  if (W/'rt/build').exists():(W/'rt/build').rename(W/'rt'/('configure-failed-'+str(time.time_ns())))
  run(['cmake','-S',(W/'rt/src').as_posix(),'-B',(W/'rt/build').as_posix(),'-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DCMAKE_CXX_COMPILER='+compiler().as_posix(),'-DCMAKE_RC_COMPILER='+(compiler().parent/'llvm-rc.exe').as_posix(),'-DCMAKE_MAKE_PROGRAM='+Path(shutil.which('ninja')).as_posix(),'-DPS2_GENERATED='+(W/'rt/gen').as_posix(),'-DPS2_WGPU_DIR='+(DEPS/'wgpu-windows').as_posix(),'-DSDL2_DIR='+(DEPS/'SDL2-2.30.0/cmake').as_posix(),'-DCMAKE_EXPORT_COMPILE_COMMANDS=ON','-DCMAKE_OBJECT_PATH_MAX=200'],'configure-explorer',ENV)
 run(['cmake','--build',W/'rt/build','--target','ps2run','-j','6'],'build-explorer-'+tag,ENV)
 for src in [DEPS/'SDL2-2.30.0/lib/x64/SDL2.dll',DEPS/'wgpu-windows/lib/wgpu_native.dll']:
  assert src.is_file(),src;shutil.copyfile(src,W/'rt/build'/src.name)
def explore():
 if (W/'rt').exists():(W/'rt').rename(W/('rt.invalid-'+str(time.time_ns())))
 sync_gen('ee0');build_rt('ee0');d=W/'explora';d.mkdir()
 args=[W/'rt/build/ps2run.exe',W/'disc'/CAT['elf']['nombre'],'--disc',ISO,'--window','--misses',d/'misses.txt','--memcard',d/'card.ps2','--frames','3600','--press','300:start']
 for f in range(600,3600,300):args+=['--press',str(f)+':cross']
 # Missing-code termination is expected; capture nonzero result explicitly without accepting other errors.
 try:r=run(args,'explore-ee0',ENV,timeout=300)
 except RuntimeError:
  r=json.loads((L/'registros/explore-ee0.json').read_text())
  if not (d/'misses.txt').exists():raise
 seeds=sorted({int(s.rpartition(':')[2],16) for s in (d/'misses.txt').read_text().split()})
 assert seeds,'No discovered seeds'
 (W/'entries.txt').write_text(''.join(f'{x:x}\n' for x in seeds));return {'discovered':[hex(x) for x in seeds],'run':r}
def recipes():py([H/'genesis/recetas_ee.py','aplicar',W/'ee',W/'ee_transformado','--catalogo='+str(H/'genesis/catalogo.json')],'apply-ee-recipes')
def ee():run([W/'tools/eerecomp.exe',W/'disc'/CAT['elf']['nombre'],'--entries',W/'entries.txt','--out',W/'ee','--stats'],'generate-ee',ENV)
def route_capture(name,frames,presses):
 d=W/'captura'/name;d.mkdir(parents=True);(d/'shots').mkdir()
 env=ENV.copy();env['PS2_VU_RECORD']=str(d/'vu1');env['PS2_VU0_RECORD']=str(d/'vu0')
 args=[W/'rt/build/ps2run.exe',W/'disc'/CAT['elf']['nombre'],'--disc',ISO,'--window','--misses',d/'misses.txt','--memcard',d/'card.ps2','--frames',str(frames),'--frames-dir',d/'shots','--frame-every','600',*presses]
 r=run(args,'capture-'+name,env,timeout=240)
 text=Path(r['log']).read_text(encoding='utf-8');assert '[gpu] backend=6 ' in text and not any(x in text.lower() for x in ['llvmpipe','swiftshader','microsoft basic render','warp adapter']),'GPU identity/backend not verified'
 assert 'missing code at' not in text,'Unexpected EE miss'
 assert f'stopped after {frames} frames' in text,'Incomplete capture'
 return r
def capture():
 sync_gen('ee');build_rt('full-ee')
 presses=['--press','300:start','--press','600:cross','--press','720:right:30','--press','780:cross:30','--press','840:right:30','--press','900:circle:30','--press','1020:start:30']
 for f in range(1320,1500,36):presses+=['--press',f'{f}:square+triangle:6']
 for f in range(1400,1500,240):presses+=['--press',f'{f}:right:60']
 results={'base':route_capture('base',1500,presses)}
 for confirm in [1121,1170,1184]:
  route=H/'recorridos'/f'vs_aleatorio_c{confirm}.txt';args=[]
  for line in route.read_text(encoding='utf-8').splitlines():
   line=line.strip()
   if line and not line.startswith('#'):args+=line.split()
  results[f'c{confirm}']=route_capture(f'vs_c{confirm}',1560 if confirm==1121 else 1620,args)
 # Validate captured image contents, not just filenames, before allowing AOT generation.
 for p in (W/'captura').glob('*/vu1/*.bin'):
  assert p.stat().st_size==16384 and sha(p)=='bfa6c038820815fccf4256386d2d1b545a967a285bd1b2ff4a1ed88c8062157b',p
 for key,info in CAT['vu0'].items():assert sha(W/'captura/base/vu0'/f'{key}.bin')==info['sha256'],key
 return results
def vu1():
 b=W/'vu/vu1rec_base';e=W/'vu/vu1rec_ext';b.mkdir(parents=True);e.mkdir()
 for p in (W/'captura/base/vu1').glob('*.bin'):shutil.copyfile(p,b/p.name);shutil.copyfile(p,e/p.name)
 for p in (W/'captura').glob('vs_*/vu1/*.bin'):shutil.copyfile(p,e/p.name)
 run([W/'tools/vurecomp.exe',b,W/'vu/vu1'],'generate-vu1-base',ENV)
 run([W/'tools/vurecomp.exe',e,W/'vu/vu1_ext'],'generate-vu1-extra',ENV)
 py([H/'componer_p61.py',W/'vu/vu1_ext',W/'vu/vu1/vu1_table.cpp',W/'vu/p61_vu1.cpp'],'compose-p61')
 import re
 base=set(re.findall(r'0x([0-9A-F]{16})ull',(W/'vu/vu1/vu1_table.cpp').read_text()))
 extra=set(re.findall(r'0x([0-9A-F]{16})ull',(W/'vu/p61_vu1.cpp').read_text()))
 assert len(base)==20 and len(extra)==5 and not base&extra,(len(base),extra)
 assert extra=={'11C4016D7C80A620','7448A6159EEC227D','7AF56A62D6A66582','7CF133AA396F7430','DB2D121A42EAF5AD'}
 return {'base':sorted(base),'extra':sorted(extra),'registration_before_lookup':'final runtime integration pending'}
def vu0():
 v=W/'captura/base/vu0'
 for key,entries in [('7A849CC518A9087B','0000,0250,0750,0C30'),('485CC1C0F513796D','0000,0250,0C30')]:
  rec=W/'vu0'/('rec_'+key);py([H/'genealogia/separar_vu0.py',v,rec,key,entries],'separate-'+key)
  run([W/'tools/vurecomp_raiz.exe','--vu0-exact',rec,W/'vu0'/('vu0_'+key+'.inc'),BASE/'runtime/src/vu_micro.cpp','0'],'generate-vu0-'+key,ENV)
def g2b():
 py([H/'genealogia/genealogia_g2b.py',W/'vu0/vu0_7A849CC518A9087B.inc',W/'vu0/vu0_485CC1C0F513796D.inc',BASE/'runtime/src/vu_micro.cpp',W/'g2b/arenero'],'genealogy14')
 shutil.copyfile(W/'g2b/arenero/outputs/native592/src/pipeline_g2b.inc',W/'g2b/pipeline_g2b.inc')
 assert sha(W/'g2b/pipeline_g2b.inc')==CAT['g2b_sha256'],'G2b not byte-identical'
 return {'sha256':sha(W/'g2b/pipeline_g2b.inc')}
stage('iso',{'path':str(ISO),'sha256':sha(ISO)},[],iso)
stage('elf',{'iso':stages['iso']['info'],'disc_tool':sha(U/'scripts/disc.py')},['disc'],elf)
stage('tools',{'compiler':sha(compiler()),'sdk':{k:ENV.get(k) for k in ['WindowsSDKVersion','VCToolsVersion']},'up':sources_hash(U/'recomp'),'root':sources_hash(BASE/'recomp'),'headers':sources_hash(U/'runtime/include'),'root_headers':sources_hash(BASE/'runtime/include')},['tools'],tools)
if a.hasta=='tools':sys.exit(0)
stage('ee0',{'tools':stages['tools']['outputs'],'elf':stages['elf']['outputs']},['ee0','entries0.txt'],ee0)
stage('explora',{'ee0':stages['ee0']['outputs'],'base_snapshot':sources_hash(BASE),'prepare':sha(H/'preparar_runtime_g2.py'),'prepare_capture':sha(H/'genesis/preparar_runtime_captura.py')},['explora','entries.txt'],explore)
if a.hasta=='explora':sys.exit(0)
stage('ee',{'tools':stages['tools']['outputs'],'seeds':sha(W/'entries.txt'),'elf':stages['elf']['outputs']},['ee'],ee)
stage('recipes',{'ee':stages['ee']['outputs'],'recipe':sha(H/'genesis/recetas_ee.py'),'recipe_data':sources_hash(H/'genesis/recetas')},['ee_transformado'],recipes)
stage('captura',{'ee':stages['ee']['outputs'],'routes':{p.name:sha(p) for p in sorted((H/'recorridos').glob('*.txt'))},'runtime':sources_hash(BASE/'runtime'),'host':sources_hash(BASE/'host'),'prepare':sources_hash(H/'genesis'),'dependencies':{str(p):sha(p) for p in [DEPS/'SDL2-2.30.0/lib/x64/SDL2.dll',DEPS/'wgpu-windows/lib/wgpu_native.dll']}},['captura'],capture)
if a.hasta=='captura':sys.exit(0)
stage('vu1',{'captures':{k:v for k,v in stages['captura']['outputs'].items() if '/vu1/' in k and k.endswith('.bin')},'tools':stages['tools']['outputs'],'composer':sha(H/'componer_p61.py')},['vu'],vu1)
stage('vu0',{'captures':{k:v for k,v in stages['captura']['outputs'].items() if 'base/vu0/' in k},'tools':stages['tools']['outputs'],'splitter':sha(H/'genealogia/separar_vu0.py')},['vu0'],vu0)
stage('g2b',{'vu0':stages['vu0']['outputs'],'genealogy':sources_hash(H/'genealogia')},['g2b'],g2b)
