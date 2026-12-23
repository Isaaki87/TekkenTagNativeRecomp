# DOBLE FILO H6 (E-DIV) capture = T3 H2 recipe with the E-DIV binary. Original header: DOBLE FILO T3 H2: ONE process (same replay as H1, stops at vblank 15600). Captures scenes 15598-15599 (draws.tsv + target images), full VRAM at the stop (PSMCT16 lossless, 4 MB), frame_15600 only (determinism vs H1).. C1 binary unchanged, state atlas-v7-S08 (frame 14193, read-only, SHA checked before/after),
# player input of the 18-Nov Arcade session re-injected with --press (port 0, from its PS2_TRACE_PAD log), PS2_TRACE_PAD=1 again so the
# replayed button changes can be compared frame by frame with the original ones. --run 1420 (-> 15613), --frames-dir every 10 frames
# (also forces the single-thread host, as in T1b/T2).
import pathlib,json,os,subprocess,hashlib,re,sys,shutil
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent
EXE=O/'doble_filo/ediv/build/ediv/ps2run.exe';EXE_SHA=json.loads((O/'doble_filo/ediv/construir_ediv.json').read_text())['exe']['sha256']  # H6: E-DIV binary, H2 recipe unchanged
SES=O/'capturas_arcade/20261118-205640-c5724ff92de2'
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
assert sha(EXE)==EXE_SHA
src=json.loads((O/'forja_ii/runs/atlas-v7-S08/recipe.json').read_text());st=pathlib.Path(src['command'][src['command'].index('--load-state')+1]);assert sha(st)==src['state_sha256']
F0,RUN=14193,1407
NAMES=["select","l3","r3","start","up","right","down","left","l2","r2","l1","r1","triangle","circle","cross","square"]
ev=[(int(m.group(1)),int(m.group(3),16)) for m in re.finditer(r'\[host-pad\] f (\d+) port (\d) buttons ([0-9A-F]{4})',(SES/'game-stderr.log').read_text(encoding='latin-1')) if m.group(2)=='0']
before=[e for e in ev if e[0]<F0];assert before[-1][1]==0,'a button is held when S08 is loaded'
sel=[e for e in ev if F0<=e[0]<=F0+RUN]
presses=[]
for (f,m),nxt in zip(sel,sel[1:]+[(F0+RUN+1,0)]):
    if m:presses.append('%d:%s:%d'%(f,'+'.join(NAMES[b] for b in range(16) if m>>b&1),nxt[0]-f))
d=O/'doble_filo/ediv/validacion/captura15600';d.mkdir(parents=True,exist_ok=False);(d/'work').mkdir();fd=d/'frames';fd.mkdir()
print('free MB',shutil.disk_usage(d).free//2**20,'presses',len(presses))
cmd=[str(EXE)]+src['command'][1:];k=cmd.index('--run');cmd[k+1]=str(RUN)
for p in presses:cmd+=['--press',p]
cmd+=['--frames-dir',str(fd),'--frame-every','15600'];cap=d/'captura';cap.mkdir();vram=d/'vram_ct16_completa.ppm'
env={k2:v for k2,v in os.environ.items() if not k2.startswith(('PS2_','LLVM_PROFILE'))}
env.update({k2:v for k2,v in src['environment'].items() if k2!='PS2_BENCH'});env['PS2_TRACE_PAD']='1';env['PS2_CAPTURE']='15598,'+str(cap)+',3';env['PS2_DUMP_VRAM']='0,16,2,1024,2048,'+str(vram);env['PATH']=str(O/'phase74/F74')+';'+env['PATH']
(d/'recipe.json').write_text(json.dumps({'cmd':cmd,'env':{k2:v for k2,v in env.items() if k2.startswith('PS2_')},'exe_sha256':EXE_SHA,'state_sha256':src['state_sha256'],
    'original_pad_events':sel},indent=1),encoding='utf-8')
with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(1800)
rep=[(int(m.group(1)),int(m.group(3),16)) for m in re.finditer(r'\[host-pad\] f (\d+) port (\d) buttons ([0-9A-F]{4})',(d/'stderr.log').read_text(encoding='latin-1')) if m.group(2)=='0']
r={'rc':rc,'state_unchanged':sha(st)==src['state_sha256'],'presses':presses,'pad_original':sel,'pad_replay':rep,'pad_identical':rep==sel,
   'frames':{p.name:sha(p) for p in sorted(fd.glob('*.ppm'))},'stderr_sha256':sha(d/'stderr.log'),'vram':[vram.stat().st_size,sha(vram)] if vram.exists() else None,'frame_15600_igual_reproduccion_ediv':sha(fd/'frame_15600.ppm')==json.loads((O/'doble_filo/ediv/validacion_reproduccion.json').read_text())['ediv']['frames']['frame_15600.ppm'],'captura':{p.name:[p.stat().st_size,sha(p)] for p in sorted(cap.iterdir())},'tail':(d/'stderr.log').read_text(encoding='latin-1')[-400:]}
(O/'doble_filo/ediv/validacion_captura15600.json').write_text(json.dumps(r,indent=1),encoding='utf-8')
print('rc',rc,'state ok',r['state_unchanged'],'frames',len(r['frames']),'pad identical',r['pad_identical'],len(sel),len(rep));print(r['tail'])
