# DOBLE FILO A1: control for the PS2_VU_CHECK rate: base F12-V7 on S11 (new programs interpreted there, so not sampled).
import pathlib,json,os,subprocess,hashlib,re
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent;BASE=O/'crisol/cr_v7/build/ps2run.exe'
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
assert sha(BASE)=='68f8baa09ee65a6ad712ccc76e846a5e5966f142656ffa3c3fd84476d7615da6'
src=json.loads((O/'forja_ii/runs/atlas-v7-S11/recipe.json').read_text());cmd=[str(BASE)]+src['command'][1:]
state=pathlib.Path(cmd[cmd.index('--load-state')+1]);assert sha(state)==src['state_sha256']
env={k:v for k,v in os.environ.items() if not k.startswith(('PS2_','LLVM_PROFILE'))};env.update(src['environment'])
env.update(PS2_VU_CHECK='1',PS2_STATE_ESTIMATED_BYTES='0');env['PATH']=str(O/'phase74/F74')+';'+env['PATH']
d=R/'validacion/check-S11-base';d.mkdir();(d/'work').mkdir()
with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(cmd,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(120)
t=(d/'stderr.log').read_text(encoding='latin-1');assert sha(state)==src['state_sha256']
r={'rc':rc,'summary':re.findall(r'\[vu-check-summary\][^\n]+',t)[-1:],'detail':sorted(set(re.findall(r'\[vu-check\] key ([0-9A-F]+) entry [0-9A-F]+ call \d+: (.*)',t)))}
(R/'check_base_a1.json').write_text(json.dumps(r,indent=1),encoding='utf-8');print(r)
