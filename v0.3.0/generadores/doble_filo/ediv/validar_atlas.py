# DOBLE FILO H6 phase 4: C1 vs E-DIV on the 19 atlas states + character selection (legacy-selection-2-F12), no inputs, same recipe
# (--run 180, single-thread via --frames-dir every 60) + EE RAM at the stop (PS2_DUMP). Then timing (threaded, recipe PS2_BENCH window):
# S11 snow ABBA, S09 (stage 5 market) AB, S13 AB. RAM dumps and identical frames are own temporaries: hashed then removed.
import pathlib,json,os,subprocess,hashlib,re,statistics
import numpy as np
E=pathlib.Path(__file__).resolve().parent;O=E.parents[1]
BIN={'c1':O/'doble_filo/c1/build/c1/ps2run.exe','ediv':E/'build/ediv/ps2run.exe'}
EXP={'c1':'fb3cdaf15e0712a40ee9f02b2bf8625a6d724d4904444b63ca71d85c238a3eaa','ediv':json.loads((E/'construir_ediv.json').read_text())['exe']['sha256']}
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<22),b''):h.update(b)
    return h.hexdigest()
for k in BIN:assert sha(BIN[k])==EXP[k]
V=E/'validacion/atlas';V.mkdir(parents=True,exist_ok=False)
res={'equivalencia':[],'rendimiento':[]}
def save():(E/'validacion_atlas.json').write_text(json.dumps(res,indent=1),encoding='utf-8')
def recipe(name):return json.loads((O/'forja_ii/runs'/name/'recipe.json').read_text())
def launch(name,k,tag,frames):
    src=recipe(name);cmd=[str(BIN[k])]+src['command'][1:];st=pathlib.Path(cmd[cmd.index('--load-state')+1]);assert sha(st)==src['state_sha256']
    env={a:b for a,b in os.environ.items() if not a.startswith(('PS2_','LLVM_PROFILE'))};env.update(src['environment']);env['PS2_STATE_ESTIMATED_BYTES']='0'
    env['PATH']=str(O/'phase74/F74')+';'+env['PATH'];d=V/tag;(d/'work').mkdir(parents=True)
    if frames:
        env.pop('PS2_BENCH',None);i=cmd.index('--run');cmd[i+1]='180';(d/'frames').mkdir();cmd+=['--frames-dir',str(d/'frames'),'--frame-every','60'];env['PS2_DUMP']=str(d/'ram.bin')
    with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(300)
    assert sha(st)==src['state_sha256'],'state changed'
    return rc,d,(d/'stderr.log').read_text(encoding='latin-1')+(d/'stdout.log').read_text(encoding='latin-1')
names=['atlas-v7-S%02d'%i for i in range(1,20)]+['legacy-selection-2-F12']
for nm in names:
    row={'escena':nm}
    for k in BIN:
        rc,d,txt=launch(nm,k,'%s-%s'%(nm,k),True)
        row[k]={'rc':rc,'stop':re.findall(r'\[ee\] stopped after (\d+) frames, (\d+) cycles',txt),'frames':{p.name:sha(p) for p in sorted((d/'frames').glob('*.ppm'))},
                'ram':sha(d/'ram.bin') if (d/'ram.bin').exists() else None}
    a=(V/('%s-c1'%nm)/'ram.bin').read_bytes()[:32<<20];b=(V/('%s-ediv'%nm)/'ram.bin').read_bytes()[:32<<20]
    A=np.frombuffer(a,np.uint8);B=np.frombuffer(b,np.uint8);dif=np.nonzero(A!=B)[0]
    row['ram_ee_bytes_distintos']=int(len(dif));row['ram_ee_rangos']=[hex(int(dif.min())),hex(int(dif.max()))] if len(dif) else None
    row['ciclos_iguales']=row['c1']['stop']==row['ediv']['stop']
    fr=sorted(set(row['c1']['frames'])|set(row['ediv']['frames']))
    row['frames_iguales']=[n for n in fr if row['c1']['frames'].get(n)==row['ediv']['frames'].get(n)]
    row['frames_distintos']=[n for n in fr if n not in row['frames_iguales']]
    for n in fr:
        pa,pb=V/('%s-c1'%nm)/'frames'/n,V/('%s-ediv'%nm)/'frames'/n
        if n in row['frames_distintos'] and pa.exists() and pb.exists():
            ia=np.asarray(bytearray(pa.read_bytes()[-640*448*3:]),np.uint8).reshape(448,640,3).astype(int);ib=np.asarray(bytearray(pb.read_bytes()[-640*448*3:]),np.uint8).reshape(448,640,3).astype(int)
            m=np.abs(ia-ib).max(-1)>0;ys,xs=np.nonzero(m);row.setdefault('dif_px',{})[n]=[int(m.sum()),int(xs.min()),int(ys.min()),int(xs.max()),int(ys.max())]
    for k in BIN:  # temporaries: RAM dumps always, frames only when identical
        d=V/('%s-%s'%(nm,k));(d/'ram.bin').unlink()
        for n in row['frames_iguales']:
            p=d/'frames'/n
            if p.exists():p.unlink()
    res['equivalencia'].append(row);save()
    print(nm,'ciclos iguales',row['ciclos_iguales'],'RAM dif',row['ram_ee_bytes_distintos'],'frames dif',row['frames_distintos'],row.get('dif_px'),flush=True)
def stats(xs):
    s=sorted(xs);q=lambda p:s[min(len(s)-1,int(p*len(s)))]
    return {'n':len(s),'media_ms':statistics.fmean(s),'p95_ms':q(.95),'p99_ms':q(.99),'>16.67':sum(x>16.67 for x in s),'>20':sum(x>20 for x in s)}
for nm,order in [('atlas-v7-S11','ABBA'),('atlas-v7-S09','AB'),('atlas-v7-S13','AB')]:
    for j,c in enumerate(order):
        k='c1' if c=='A' else 'ediv';rc,d,txt=launch(nm,k,'t-%s-%d-%s'%(nm,j,k),False)
        a=txt.find('[bench] frame-ms');b=txt.find('[bench] waits',a)
        xs=list(map(float,re.sub(r'\[[a-z0-9-]+\][^\n]*\n','',txt[a+len('[bench] frame-ms'):b]).split())) if a>=0 else []
        r={'escena':nm,'orden':j,'binario':k,'rc':rc,'stats':stats(xs) if xs else None,'cpu_ventana':re.findall(r'cpu-window-seconds ([\d.]+)',txt),
           'waits':re.findall(r'\[bench\] waits[^\n]+',txt),'vu1i':[int(x) for x in re.findall(r'vu1 interpreted (\d+)/s',txt)],'stop':re.findall(r'\[ee\] stopped[^\n]+',txt)}
        res['rendimiento'].append(r);save();print('T',nm,j,k,rc,r['stats'] and round(r['stats']['media_ms'],3),r['cpu_ventana'],r['waits'],flush=True)
