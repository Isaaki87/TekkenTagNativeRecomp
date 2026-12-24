# C1 criteria 2, 5, 6. (2) end state f0+180 base combined vs C1 (default mezcla), Brasil + Templo (temporary states in argv[1], deleted
# after comparing). (5) GPU cost: C1 binary, PS2_C1_FIELDS off/mezcla/paridad in order A B C C B A, PS2_GPU_PROFILE 30 frames, commands
# paired by (frame, index, entry). (6) Brasil timing base vs C1 with the F-70 bench recipe.
import pathlib,json,os,subprocess,hashlib,sys,re,statistics
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent
BASE=O/'doble_filo/b1/build/combinada/ps2run.exe';C1=R/'build/c1/ps2run.exe'
SHA={BASE:'1528bc44630520ca9e36f67c62de615eb29e0a3d5cccfc23136d670d12b740ba',C1:json.loads((R/'build_c1.json').read_text())['exe_sha256']}
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<22),b''):h.update(b)
    return h.hexdigest()
for e,h in SHA.items():assert sha(e)==h
TMP=pathlib.Path(sys.argv[1]);TMP.mkdir(parents=True,exist_ok=True);assert not any(TMP.iterdir())
REC={'brasil':O/'forja_ii/runs/gpu-brasil/recipe.json','templo':O/'forja_ii/runs/gpu-templo_ref/recipe.json'}
runs=R/'runs';res={'equivalence':{},'gpu':{},'timing':[]}
def save():(R/'validacion_estado_coste.json').write_text(json.dumps(res,indent=1),encoding='utf-8')
def launch(tag,exe,scene,extra,save_state=None):
    src=json.loads(REC[scene].read_text());cmd=[str(exe)]+src['command'][1:];st=pathlib.Path(cmd[cmd.index('--load-state')+1]);h=sha(st)
    env={k:v for k,v in os.environ.items() if not k.startswith(('PS2_','LLVM_PROFILE'))}|{k:v for k,v in src['environment'].items() if k not in('PS2_GPU_PROFILE','PS2_BENCH')}|extra
    env['PS2_STATE_ESTIMATED_BYTES']='0';env['PATH']=str(O/'phase74/F74')+';'+env['PATH']
    if save_state:cmd=cmd[:-1]+['--save-state','%d:%s'%(src['frame']+180,save_state),'--window']
    d=runs/tag;d.mkdir();(d/'work').mkdir()
    (d/'recipe.json').write_text(json.dumps({'cmd':cmd,'env':{k:v for k,v in env.items() if k.startswith('PS2_')},'exe_sha256':SHA[exe]},indent=1),encoding='utf-8')
    with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(180)
    assert rc==0 and sha(st)==h,(tag,rc);return src,(d/'stderr.log').read_text(encoding='latin-1')
# (2)
for scene in ['brasil','templo']:
    out={}
    for nm,exe in [('base',BASE),('c1',C1)]:
        t=TMP/('%s-%s.state'%(scene,nm));_,log=launch('estado-%s-%s'%(scene,nm),exe,scene,{},t)
        out[nm]={'sha256':sha(t),'bytes':t.stat().st_size,'stop':re.findall(r'\[ee\] stopped[^\n]+',log)};t.unlink()
    out['identical']=out['base']['sha256']==out['c1']['sha256'];res['equivalence'][scene]=out;save();print('EQ',scene,out['identical'],out['base']['stop'],flush=True)
# (5)
def prof(p):
    d={}
    for l in p.read_text().splitlines():
        t=l.split()
        if len(t)>=4 and t[0].isdigit():d[(t[0],t[1],t[2])]=int(t[3])
    return d
profs={}
for k,m in enumerate(['off','mezcla','paridad','paridad','mezcla','off']):
    src=json.loads(REC['brasil'].read_text());f0=src['frame'];pf=runs/('gpu-%d-%s.prof'%(k,m))
    launch('gpu-%d-%s'%(k,m),C1,'brasil',{'PS2_C1_FIELDS':m,'PS2_GPU_PROFILE':'%d,%d,%s'%(f0+60,f0+89,pf.as_posix())})
    profs.setdefault(m,[]).append(prof(pf))
keys=set.intersection(*[set(p) for v in profs.values() for p in v]);frames=len({k[0] for k in keys})
def tot(p,name=None):return sum(v for k,v in p.items() if k in keys and (name is None or k[2]==name))/1e6/frames
res['gpu']={'paired_commands':len(keys),'frames':frames,'entries':sorted({k[2] for k in keys}),
            'display_ms_per_frame':{m:[tot(p,'display') for p in v] for m,v in profs.items()},'all_ms_per_frame':{m:[tot(p) for p in v] for m,v in profs.items()}}
save();print('GPU',json.dumps(res['gpu']),flush=True)
# (6)
for k,(nm,exe) in enumerate([('base',BASE),('c1',C1),('c1',C1),('base',BASE)]):
    src=json.loads(REC['brasil'].read_text());f0=src['frame']
    _,log=launch('tiempo-%d-%s'%(k,nm),exe,'brasil',{'PS2_BENCH':'%d,%d'%(f0+60,f0+180)})
    a=log.find('[bench] frame-ms');b=log.find('[bench] waits',a);xs=sorted(map(float,re.sub(r'\[[a-z0-9-]+\][^\n]*\n','',log[a+16:b]).split()))
    q=lambda p:xs[min(len(xs)-1,int(p*len(xs)))]
    res['timing'].append({'k':k,'build':nm,'n':len(xs),'mean_ms':statistics.fmean(xs),'p95_ms':q(.95),'p99_ms':q(.99),'over_20':sum(x>20 for x in xs)});save()
    print('T',res['timing'][-1],flush=True)
