# DOBLE FILO H6 phase 3/4a: S08 + original pad input (H1 recipe, --run 1420, frames every 10, PS2_TRACE_PAD) with C1 and with E-DIV,
# + EE RAM at the stop (PS2_DUMP). Same configuration for both. Output: per-sample frame equality, first divergent sample, pad equality,
# EE RAM difference regions. RAM dumps are own temporaries: hashed, analysed, then removed.
import pathlib,json,os,subprocess,hashlib,re,sys
E=pathlib.Path(__file__).resolve().parent;O=E.parents[1]
SES=O/'capturas_arcade/20261118-205640-c5724ff92de2'
BIN={'c1':(O/'doble_filo/c1/build/c1/ps2run.exe','fb3cdaf15e0712a40ee9f02b2bf8625a6d724d4904444b63ca71d85c238a3eaa'),
     'ediv':(E/'build/ediv/ps2run.exe',json.loads((E/'construir_ediv.json').read_text())['exe']['sha256'])}
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<22),b''):h.update(b)
    return h.hexdigest()
for k,(e,h) in BIN.items():assert sha(e)==h,k
h1=json.loads((O/'doble_filo/t3/h1/recipe.json').read_text())
src=json.loads((O/'forja_ii/runs/atlas-v7-S08/recipe.json').read_text());st=pathlib.Path(src['command'][src['command'].index('--load-state')+1])
assert sha(st)==src['state_sha256']
V=E/'validacion/reproduccion';V.mkdir(parents=True,exist_ok=False)
res={}
for k,(exe,_) in BIN.items():
    d=V/k;(d/'work').mkdir(parents=True);(d/'frames').mkdir()
    cmd=[str(exe)]+h1['cmd'][1:];i=cmd.index('--frames-dir');cmd[i+1]=str(d/'frames')
    env={a:b for a,b in os.environ.items() if not a.startswith(('PS2_','LLVM_PROFILE'))};env.update(h1['env']);env['PS2_DUMP']=str(d/'ram.bin')
    env['PATH']=str(O/'phase74/F74')+';'+env['PATH']
    with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(1800)
    txt=(d/'stderr.log').read_text(encoding='latin-1')
    res[k]={'rc':rc,'state_unchanged':sha(st)==src['state_sha256'],'frames':{p.name:sha(p) for p in sorted((d/'frames').glob('*.ppm'))},
            'pad':re.findall(r'\[host-pad\] f (\d+) port 0 buttons ([0-9A-F]{4})',txt),'stop':re.findall(r'\[ee\] stopped[^\n]+',txt),'ram_sha256':sha(d/'ram.bin')}
    print(k,rc,res[k]['state_unchanged'],len(res[k]['frames']),res[k]['stop'],flush=True)
# frames
names=sorted(res['c1']['frames']);eq=[n for n in names if res['c1']['frames'][n]==res['ediv']['frames'].get(n)]
first=next((n for n in names if res['c1']['frames'][n]!=res['ediv']['frames'].get(n)),None)
res['comparacion']={'muestras':len(names),'iguales':len(eq),'primera_distinta':first,'pad_igual':res['c1']['pad']==res['ediv']['pad']}
# H1 determinism: C1 run vs the 9 frames kept from H1
h1f=json.loads((O/'doble_filo/t3/h1_ejecucion.json').read_text())['frames']
res['comparacion']['c1_igual_a_H1']={n:res['c1']['frames'].get(n)==h for n,h in h1f.items() if n in res['c1']['frames']}
# EE RAM diff (first 32 MB = EE RAM)
a=(V/'c1/ram.bin').read_bytes()[:32<<20];b=(V/'ediv/ram.bin').read_bytes()[:32<<20]
import numpy as np
A=np.frombuffer(a,np.uint8);B=np.frombuffer(b,np.uint8);diff=np.nonzero(A!=B)[0]
regions=[]
if len(diff):
    start=prev=int(diff[0])
    for x in diff[1:]:
        x=int(x)
        if x-prev>256:regions.append((start,prev));start=x
        prev=x
    regions.append((start,prev))
res['ram_ee']={'bytes_distintos':int(len(diff)),'regiones':len(regions),'regiones_mayores':sorted([[hex(s),hex(e),e-s+1] for s,e in regions],key=lambda r:-r[2])[:40]}
(E/'validacion_reproduccion.json').write_text(json.dumps(res,indent=1),encoding='utf-8')
print(json.dumps(res['comparacion'],indent=1));print('RAM',res['ram_ee']['bytes_distintos'],res['ram_ee']['regiones'],res['ram_ee']['regiones_mayores'][:12])
