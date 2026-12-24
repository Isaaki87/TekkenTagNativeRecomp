# C1 criteria 3 and 4: frame dumps of C1 with PS2_C1_FIELDS=off and =mezcla (same recipe as P2), compared offline with the P2 base dumps.
import pathlib,json,os,subprocess,hashlib,sys
import numpy as np
R=pathlib.Path(__file__).resolve().parent;O=R.parent.parent;P2=O/'doble_filo/entrelazado'
EXE=R/'build/c1/ps2run.exe';EXE_SHA=json.loads((R/'build_c1.json').read_text())['exe_sha256']
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
assert sha(EXE)==EXE_SHA
runs=R/'runs';runs.mkdir(exist_ok=True);res={}
def ppm(p):
    b=p.read_bytes();parts=b.split(b'\n',3);w,h=map(int,parts[1].split());return np.frombuffer(parts[3],np.uint8).reshape(h,w,3)
def bob(f,p):
    o=np.empty((448,640,3),np.uint8)
    if p==0:o[0::2]=f;o[1::2]=f
    else:o[1::2]=f;o[2::2]=f[:-1];o[0]=f[0]
    return o
cp=json.loads((P2/'reconstruccion.json').read_text())
for scene,run,first in [('brasil','p2-brasil','frame_50872.ppm'),('templo','p2-templo','frame_03913.ppm')]:
    base_rec=json.loads((P2/'runs'/run/'recipe.json').read_text());cmd=[str(EXE)]+base_rec['cmd'][1:]
    st=pathlib.Path(cmd[cmd.index('--load-state')+1]);h0=sha(st)
    for mode in ['off','mezcla']:
        d=runs/('volcado-%s-%s'%(scene,mode));d.mkdir();(d/'work').mkdir();fd=d/'frames';fd.mkdir()
        c=list(cmd);i=c.index('--frames-dir');c[i+1]=str(fd)
        env={k:v for k,v in os.environ.items() if not k.startswith(('PS2_','LLVM_PROFILE'))}|{k:v for k,v in base_rec['env'].items() if k not in('PS2_TRACE_GSSEQ','PS2_TRACE_DISPLAY')}
        env['PS2_C1_FIELDS']=mode;env['PATH']=str(O/'phase74/F74')+';'+env['PATH']
        (d/'recipe.json').write_text(json.dumps({'cmd':c,'env':{k:v for k,v in env.items() if k.startswith('PS2_')},'exe_sha256':EXE_SHA},indent=1),encoding='utf-8')
        with open(d/'stdout.log','wb') as fo,open(d/'stderr.log','wb') as fe:rc=subprocess.Popen(c,cwd=d/'work',env=env,stdout=fo,stderr=fe).wait(180)
        assert rc==0 and sha(st)==h0,(scene,mode,rc)
    bfiles=sorted((P2/'runs'/run/'frames').glob('*.ppm'));names=[f.name for f in bfiles]
    off=sorted((runs/('volcado-%s-off'%scene)/'frames').glob('*.ppm'));mez=sorted((runs/('volcado-%s-mezcla'%scene)/'frames').glob('*.ppm'))
    r={'off_identical_to_base':[sha(a)==sha(b) for a,b in zip(off,bfiles)],'names':names}
    # content-derived parity from P2 (reconstruccion.json pairs: parity of frame n); frame k0 parity = opposite of the next one
    par={p['n']:p['parity'] for p in cp[scene]['pairs']};first_p=1-par[names[1]];par[names[0]]=first_p
    fields=[ppm(f)[0::2] for f in bfiles];rows=[]
    for k,f in enumerate(mez):
        m=ppm(f);p=par[names[k]]
        rows.append({'frame':names[k],'parity_content':p,'equals_bob_content_parity':bool((m==bob(fields[k],p)).all()),'equals_bob_other_parity':bool((m==bob(fields[k],1-p)).all())})
    r['mezcla']=rows
    # (3) model check: avg of consecutive mezcla dumps == P2 image 3 for the stored pair (frame index 3)
    import PIL.Image as Image
    tag={'brasil':'brasil-frame_50875','templo':'templo-frame_03916'}[scene]
    m3=np.asarray(Image.open(P2/'imagenes'/(tag+'-3_mezcla_desplazamiento.png')).convert('RGB'))
    a=ppm(mez[3]).astype(np.uint16);b=ppm(mez[2]).astype(np.uint16);avg=((a+b)>>1).astype(np.uint8)
    r['avg_dumps_equals_P2_image3']=bool((avg==m3).all());res[scene]=r;print(scene,json.dumps(r,indent=1),flush=True)
(R/'validacion_volcados.json').write_text(json.dumps(res,indent=1),encoding='utf-8')
