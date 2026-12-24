# DOBLE FILO A1 step 3: (1) end-state equivalence base F12-V7 vs A1, (2) timing ABBA, (3) PS2_VU_CHECK sample on S11.
# Output states are own temporaries in the session scratchpad (argv[1]); size+SHA are recorded and the exact files are removed after
# comparing. Peak 2 states x ~46 MB. Original states are only read and are hash-verified before and after.
import pathlib,json,os,subprocess,hashlib,time,re,sys,statistics
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent
BASE=O/'crisol/cr_v7/build/ps2run.exe';A1=R/'build/ps2run.exe'
EXP={BASE:'68f8baa09ee65a6ad712ccc76e846a5e5966f142656ffa3c3fd84476d7615da6',A1:json.loads((R/'build_a1.json').read_text())['exe_sha256']}
TMP=pathlib.Path(sys.argv[1]);TMP.mkdir(parents=True,exist_ok=True);assert not any(TMP.iterdir())
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<22),b''):h.update(b)
    return h.hexdigest()
for e,h in EXP.items():assert sha(e)==h
def recipe(i):return json.loads((O/('forja_ii/runs/atlas-v7-S%02d/recipe.json'%i)).read_text())
def env_for(src,extra):
    env={k:v for k,v in os.environ.items() if not k.startswith(('PS2_','LLVM_PROFILE'))};env.update(src['environment']);env.update(extra)
    env['PS2_STATE_ESTIMATED_BYTES']='0';env['PATH']=str(O/'phase74/F74')+';'+env['PATH'];return env
out=R/'validacion';out.mkdir(exist_ok=False);res={'equivalence':[],'timing':[],'check':None}
def save():(R/'validacion_a1.json').write_text(json.dumps(res,indent=1),encoding='utf-8')
def launch(exe,i,tag,extra,save_state=None,timeout=120):
    src=recipe(i);cmd=[str(exe)]+src['command'][1:];state=pathlib.Path(cmd[cmd.index('--load-state')+1]);assert sha(state)==src['state_sha256']
    env=env_for(src,extra)
    if save_state:cmd=cmd[:-1]+['--save-state','%d:%s'%(src['frame']+180,save_state),'--window'];env.pop('PS2_BENCH',None)
    d=out/tag;d.mkdir();(d/'work').mkdir()
    with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(timeout)
    text=(d/'stderr.log').read_text(encoding='latin-1')+(d/'stdout.log').read_text(encoding='latin-1')
    assert sha(state)==src['state_sha256'],'state changed!'
    return rc,text
# (1) equivalence
for i in [10,11,14,17,4,13]:
    row={'state':i}
    for exe,nm in [(BASE,'base'),(A1,'a1')]:
        st=TMP/('S%02d-%s.state'%(i,nm));rc,text=launch(exe,i,'eq-S%02d-%s'%(i,nm),{},st)
        row[nm]={'rc':rc,'bytes':st.stat().st_size if st.exists() else None,'sha256':sha(st) if st.exists() else None,'stop':re.findall(r'\[ee\] stopped[^\n]+',text),
                 'vu1_interpreted_per_s':[int(x) for x in re.findall(r'vu1 interpreted (\d+)/s',text)],'vu0':re.findall(r'\[vu0-stats\][^\n]+',text)}
    row['identical']=row['base']['sha256'] is not None and row['base']['sha256']==row['a1']['sha256']
    for nm in ['base','a1']:
        st=TMP/('S%02d-%s.state'%(i,nm))
        if st.exists() and st.parent==TMP:st.unlink()
    res['equivalence'].append(row);save();print('EQ',i,row['identical'],row['base']['stop'],row['a1']['stop'],row['a1']['vu1_interpreted_per_s'],flush=True)
# (2) timing ABBA: S10/S11 two pairs, S14/S17 one pair
def stats(xs):
    s=sorted(xs);q=lambda p:s[min(len(s)-1,int(p*len(s)))]
    return {'n':len(s),'mean_ms':statistics.fmean(s),'p95_ms':q(.95),'p99_ms':q(.99),'over_16_67':sum(x>16.67 for x in s),'over_20':sum(x>20 for x in s)}
for i,order in [(10,'ABBA'),(11,'ABBA'),(14,'AB'),(17,'AB')]:
    for k,c in enumerate(order):
        exe=BASE if c=='A' else A1;rc,text=launch(exe,i,'t-S%02d-%d-%s'%(i,k,c),{})
        a=text.find('[bench] frame-ms');b=text.find('[bench] waits',a)
        xs=list(map(float,re.sub(r'\[[a-z0-9-]+\][^\n]*\n','',text[a+len('[bench] frame-ms'):b]).split())) if a>=0 else []
        r={'state':i,'k':k,'build':'base' if c=='A' else 'a1','rc':rc,'stats':stats(xs) if xs else None,'vu1i':[int(x) for x in re.findall(r'vu1 interpreted (\d+)/s',text)],
           'title':re.findall(r'\[present-callback\][^\n]+',text),'stop':re.findall(r'\[ee\] stopped[^\n]+',text)}
        res['timing'].append(r);save();print('T',i,k,r['build'],rc,r['stats'] and round(r['stats']['mean_ms'],3),r['vu1i'],flush=True)
# (3) PS2_VU_CHECK sampled comparison vs the interpreter on S11 with A1
rc,text=launch(A1,11,'check-S11-a1',{'PS2_VU_CHECK':'1'})
res['check']={'rc':rc,'lines':[l for l in text.splitlines() if re.search(r'check|mismatch',l,re.I)][:60]};save();print('CHECK rc',rc,len(res['check']['lines']))
