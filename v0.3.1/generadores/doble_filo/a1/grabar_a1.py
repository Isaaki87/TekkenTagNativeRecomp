# DOBLE FILO A1 step 1: record the VU1 programs that F12-V7 interprets in S10/S11/S14/S17 (X0 atlas), PS2_VU_RECORD only.
import pathlib,json,os,subprocess,hashlib,time,re,sys
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent
EXE=O/'crisol/cr_v7/build/ps2run.exe';EXE_SHA='68f8baa09ee65a6ad712ccc76e846a5e5966f142656ffa3c3fd84476d7615da6'
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
assert sha(EXE)==EXE_SHA
rec=R/'vu1rec';rec.mkdir(exist_ok=False);runs=R/'rec_runs';runs.mkdir(exist_ok=False);rows=[]
for i in [10,11,14,17]:
    src=json.loads((O/('forja_ii/runs/atlas-v7-S%02d/recipe.json'%i)).read_text())
    cmd=[str(EXE)]+src['command'][1:];state=pathlib.Path(cmd[cmd.index('--load-state')+1]);assert sha(state)==src['state_sha256']
    d=runs/('S%02d'%i);d.mkdir();(d/'work').mkdir()
    env={k:v for k,v in os.environ.items() if not k.startswith(('PS2_','LLVM_PROFILE'))};env.update(src['environment'])
    env.update(PS2_STATE_ESTIMATED_BYTES='0',PS2_VU_RECORD=str(rec));env['PATH']=str(O/'phase74/F74')+';'+env['PATH']
    before=set(os.listdir(rec))
    with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:
        p=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe);rc=p.wait(60)
    new=sorted(set(os.listdir(rec))-before);text=(d/'stderr.log').read_text(encoding='latin-1')
    rows.append({'state':i,'rc':rc,'new_programs':new,'stop':re.findall(r'\[ee\] stopped[^\n]+',text),'state_unchanged':sha(state)==src['state_sha256']})
    print(rows[-1],flush=True)
    if rc!=0:sys.exit(1)
(R/'grabacion.json').write_text(json.dumps({'exe_sha256':EXE_SHA,'runs':rows,'files':{f:sha(rec/f) for f in sorted(os.listdir(rec))}},indent=1),encoding='utf-8')
