"""Autonomous launcher worker. No historical project input; explicit ISO, work and dependency roots."""
from pathlib import Path
import os,sys,argparse,json,time,subprocess,hashlib,shutil
P=Path(__file__).resolve().parent
sys.path.insert(0,str(P))
from worker_job import attach
OWN_JOB=attach()
ap=argparse.ArgumentParser();ap.add_argument('action',choices=['prepare','verify']);ap.add_argument('--iso');ap.add_argument('--work',required=True);ap.add_argument('--deps',required=True);ap.add_argument('--pgo',action='store_true');a=ap.parse_args()
W=Path(a.work).resolve();D=Path(a.deps).resolve();assert W!=P and not P.is_relative_to(W),'Separate data directory required'
W.mkdir(parents=True,exist_ok=True)
os.environ['TTNR_WORKSPACE']=str(W);os.environ['TTNR_DEPS']=str(D)
sys.path.insert(0,str(P));from common import sha,write_json,run,compiler,tool_env,sources_hash
from preflight import check

def verify():
 r=json.loads((W/'active.json').read_text());assert r['schema']==3 and r['content_profile']=='COMPLETO' and r['state']=='validated'
 for p,h in r['files'].items():
  f=W/p;assert f.resolve().is_relative_to(W) and f.is_file() and sha(f)==h,'Incomplete/corrupt installation: '+p
 iso=Path(r['iso']);assert iso.is_file() and sha(iso)==r['iso_sha256'],'ISO missing or changed'
 return r

if a.action=='verify':verify();print('READY',flush=True);sys.exit(0)
assert a.iso,'ISO required'
assert shutil.disk_usage(W).free>2<<30,'At least 2 GiB available workspace required'
preflight=check(D)
required=P/'toolchain-required.json'
ISO=Path(a.iso).resolve();catalog=json.loads((P/'herramientas/genesis/catalogo.json').read_text())
assert ISO.stat().st_size==catalog['iso']['bytes'] and sha(ISO)==catalog['iso']['sha256'],'Incompatible ISO'
started=time.perf_counter();env=tool_env();env.update(TTNR_WORKSPACE=str(W),TTNR_DEPS=str(D));events=[]
audit=W/'registros';audit.mkdir(exist_ok=True)
# Python audit covers this worker only; compiler/runtime opens are separately evidenced by commands/.d.
def step(label,args):
 print('STAGE '+label,flush=True);r=run(args,'launcher-'+label,env,cwd=W,timeout=1200);events.append(r)
write_json(W/'preflight.json',{'iso_sha256':sha(ISO),'source_root':str(P),'workspace':str(W),'dependencies':str(D),'tools':preflight,'start':time.time(),'package_files':{str(p.relative_to(P)):sha(p) for p in P.rglob('*') if p.is_file() and p.suffix in ['.py','.cpp','.hpp','.h','.wgsl','.json','.txt'] and not any(q in p.parts for q in ['build','generacion','validacion','evidencia','pgo','registros'])}})
G=W/'generacion/local'
step('generacion',[sys.executable,'-I','-B',P/'genesis_windows.py','--iso',ISO,'--trabajo',G])
build_inputs={'content_profile':'COMPLETO','e2':True,'horplus':True,'motor':sources_hash(P/'fuentes/motor'),'builder':sha(P/'construir_motor.py'),'compiler':sha(compiler()),'sdk':{k:env.get(k) for k in ['WindowsSDKVersion','VCToolsVersion']},'dependencies':json.loads(required.read_text()) if required.exists() else str(D),'generated':{str(p.relative_to(G)):sha(p) for sub in ['ee_transformado','vu/vu1','vu/p61_vu1.cpp','g2b/pipeline_g2b.inc'] for p in ([G/sub] if (G/sub).is_file() else (G/sub).rglob('*')) if p.is_file()}}
identity=hashlib.sha256(json.dumps(build_inputs,sort_keys=True).encode()).hexdigest()[:16]
build_args=[sys.executable,'-I','-B',P/'construir_motor.py','--generacion',G,'--variant','B5','--build-id',identity]
if (W/'active.json').exists():
 try:
  previous=verify();previous_b=W/'build/B5'/previous['base_build_identity']
  if previous_b.is_dir():build_args+=['--reuse-build',previous_b]
 except (OSError,ValueError,KeyError,AssertionError):print('STAGE instalacion_incompleta_conservada_reconstruccion',flush=True)
step('compilacion',build_args)
exe=W/'build/B5'/identity/'bin/TekkenTag.exe';venv=env.copy();venv.update(PS2_BACKEND='vulkan',PS2_SCALE='1',PS2_VU0_MODE='on',PS2_GPU_CLUT_O1A='on',PS2_GPU_CLUT_O1B='on',PS2_GPU_CLUT_O1B_WAYS='32',PS2_GPU_DECODE_BATCH='on',PS2_PACER_MODE='interpolated',PS2_PACER_RATEFIX='1',PS2_PACER_TARGET_MS='70')
profile_receipt=None
if a.pgo:
 # PGO cache follows the actual profiled TU and its dependencies, not launcher/UI bytes.
 vu=json.loads((W/'build/B5'/identity/'runtime_vu_micro.cpp.json').read_text(encoding='utf-8'))
 normalized=vu['args'].copy()
 for flag in ['-o','-MF']:normalized[normalized.index(flag)+1]='<output>'
 profile_key=hashlib.sha256(json.dumps({'profile':'COMPLETO-F74-E2-ON','dependencies':vu['dependencies'],'compiler':sha(compiler()),'args':normalized,'routes':{p.name:sha(p) for p in (P/'herramientas/recorridos').glob('*.txt')},'frames':1800},sort_keys=True).encode()).hexdigest()
 PD=W/'pgo'/profile_key[:16];merged=PD/'merged-local.profdata';receipt=PD/'training.json'
 try:
  profile_receipt=json.loads(receipt.read_text());assert profile_receipt['key']==profile_key and sha(merged)==profile_receipt['sha256']
 except (OSError,ValueError,KeyError,AssertionError):
  if PD.exists():PD.rename(PD.with_name(PD.name+'.previous-'+str(time.time_ns())))
  PD.mkdir(parents=True);raw=PD/'raw';raw.mkdir()
  step('instrumentacion',[sys.executable,'-I','-B',P/'construir_motor.py','--generacion',G,'--variant','train5','--build-id',identity,'--reuse-build',W/'build/B5'/identity])
  training=W/'build/train5'/identity/'bin/TekkenTag.exe';runs=[]
  for route in ['arcade','vs_c1121','vs_c1170']:
   print('STAGE entrenamiento_'+route,flush=True);td=PD/route;td.mkdir();te=venv.copy();te['LLVM_PROFILE_FILE']=str(raw/(route+'-%p.profraw'))
   argv=[training,G/'disc/SLUS_200.01','--disc',ISO,'--window','--memcard',td/'new_card.ps2','--frames','1800']
   if route=='arcade':
    presses=['300:start','600:cross','720:right:30','780:cross:30','840:right:30','900:circle:30','1020:start:30']+[f'{f}:square+triangle:6' for f in range(1320,1800,36)]+[f'{f}:right:60' for f in range(1400,1800,240)]
    for press in presses:argv+=['--press',press]
   else:
    for line in (P/'herramientas/recorridos'/('vs_aleatorio_'+route[3:]+'.txt')).read_text(encoding='utf-8').splitlines():
     if line.strip() and not line.strip().startswith('#'):argv+=line.split()
   rr=run(argv,'launcher-training-'+route,te,timeout=120);text=Path(rr['log']).read_text(encoding='utf-8');produced=list(raw.glob(route+'-*.profraw'))
   assert 'stopped after 1800 frames' in text and '[ensamblaje-pgo] flush 0' in text and 'missing code at' not in text and len(produced)==1 and produced[0].stat().st_size,'Training failed; do not activate'
   runs.append(rr)
  step('perfil_nuevo',[compiler().parent/'llvm-profdata.exe','merge','-o',merged,*sorted(raw.glob('*.profraw'))])
  profile_receipt={'key':profile_key,'sha256':sha(merged),'runs':runs,'no_historical_inputs':True};write_json(receipt,profile_receipt)
 c_identity=hashlib.sha256((identity+sha(merged)).encode()).hexdigest()[:16]
 step('compilacion_pgo',[sys.executable,'-I','-B',P/'construir_motor.py','--generacion',G,'--variant','C5','--profile',merged,'--build-id',c_identity,'--reuse-build',W/'build/B5'/identity])
 exe=W/'build/C5'/c_identity/'bin/TekkenTag.exe'
print('STAGE validacion_arranque',flush=True)
smoke=run([exe,G/'disc/SLUS_200.01','--disc',ISO,'--window','--frames','3'],'launcher-smoke',venv,timeout=60)
assert 'stopped after 3 frames' in Path(smoke['log']).read_text(encoding='utf-8'),'Boot did not complete'
files=[exe,exe.parent/'SDL2.dll',exe.parent/'wgpu_native.dll',G/'disc/SLUS_200.01']
r={'schema':3,'content_profile':'COMPLETO','base_build_identity':identity,'profile_cache_id':profile_key[:16] if a.pgo else None,'state':'validated','variant':'C5' if a.pgo else 'B5','profile':profile_receipt,'build_identity':c_identity if a.pgo else identity,'iso':str(ISO),'iso_sha256':sha(ISO),'files':{str(p.relative_to(W)):sha(p) for p in files},'executable':str(exe.relative_to(W)),'elf':str((G/'disc/SLUS_200.01').relative_to(W)),'seconds':time.perf_counter()-started,'steps':events,'smoke':smoke,'validation_scope':'3-frame boot, not comprehensive gameplay certification','unknown':'A0FC retained interpreter fallback'}
# No activation until all outputs and the actual boot have succeeded. Previous receipt retained.
if (W/'active.json').exists():shutil.copyfile(W/'active.json',W/('active.previous-'+str(time.time_ns())+'.json'))
write_json(W/'active.json',r);verify();print('STAGE completado',flush=True)
