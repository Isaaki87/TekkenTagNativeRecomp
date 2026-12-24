# DOBLE FILO H6: C1 (t3/h2) vs E-DIV (ediv/validacion/captura15600) captures of the SAME emulated moment (scenes 15598-15599).
# Draw lists: TEX0 multiset differences, upload size vs TEX0 TW/TH pairs at TBP 0x3B40, glow group; raster (FBP0 image before the field pass)
# and presented frame difference maps; side-by-side crops of the fire.
import json,pathlib,re,collections
import numpy as np
from PIL import Image
E=pathlib.Path(__file__).resolve().parent;O=E.parents[1]
C={'c1':O/'doble_filo/t3/h2/captura','ediv':E/'validacion/captura15600/captura'}
F={'c1':O/'doble_filo/t3/h2/frames/frame_15600.ppm','ediv':E/'validacion/captura15600/../captura15600/frames/frame_15600.ppm'}
F['ediv']=E/'validacion/captura15600/frames/frame_15600.ppm'
def draws(d):
    L=(d/'draws.tsv').read_text().splitlines();rows=[];up={};pairs=collections.Counter()
    for l in L:
        f=l.split('\t')
        if f[0]=='transfer':
            b=int(f[2].split()[1],16);r=int(f[4].split()[1],16);up[(b>>32)&0x3FFF]=(r&0xFFF,(r>>32)&0xFFF)
        elif f[0].isdigit():
            t=int(f[7],16);rows.append((f[4],f[7],f[10][-2:],f[12],f[13]))
            tbp=t&0x3FFF
            if tbp in up:pairs[('0x%X'%tbp,'subida %dx%d'%up[tbp],'TEX0 %dx%d'%(1<<(t>>26&15),1<<(t>>30&15)))]+=1
    return rows,pairs
out={}
D={k:draws(v) for k,v in C.items()}
out['n_dibujos']={k:len(v[0]) for k,v in D.items()}
tc={k:collections.Counter(r[1] for r in v[0]) for k,v in D.items()}
out['tex0_solo_c1']={t:n for t,n in (tc['c1']-tc['ediv']).items()};out['tex0_solo_ediv']={t:n for t,n in (tc['ediv']-tc['c1']).items()}
out['pares_subida_tex0']={k:{' | '.join(p):n for p,n in sorted(v[1].items())} for k,v in D.items()}
# glow group (4 sprites, FIX 0x80, PRIM 0x256) boxes/uv in both
for k,(rows,_) in D.items():
    out.setdefault('grupo_resplandor',{})[k]=[r for r in rows if r[0]=='256' and r[1].endswith('9940BB40') or r[1].endswith('9DC0BB40')][:3]
def ppm(p):
    b=pathlib.Path(p).read_bytes();parts=b.split(b'\n',3);w,h=map(int,parts[1].split());return np.frombuffer(parts[3],np.uint8).reshape(h,w,3)
ras={k:ppm(v/'000005_fbp000_psm01.ppm')[:448] for k,v in C.items()}
pre={k:ppm(v) for k,v in F.items()}
for nm,im in (('raster_15598',ras),('presentado_15600',pre)):
    d=np.abs(im['c1'].astype(int)-im['ediv'].astype(int)).max(-1)>0;ys,xs=np.nonzero(d)
    out.setdefault('diferencias',{})[nm]={'px':int(d.sum()),'bbox':[int(xs.min()),int(ys.min()),int(xs.max()),int(ys.max())] if len(xs) else None}
crop=(280,80,450,240)
tiles=[Image.fromarray(im[crop[1]:crop[3],crop[0]:crop[2]]).resize(((crop[2]-crop[0])*3,(crop[3]-crop[1])*3),Image.NEAREST) for im in (ras['c1'],ras['ediv'],pre['c1'],pre['ediv'])]
o=Image.new('RGB',(tiles[0].width*2+10,tiles[0].height*2+10),'black')
for i,t in enumerate(tiles):o.paste(t,((i%2)*(t.width+10),(i//2)*(t.height+10)))
o.save(E/'comparacion_fuego_15600_c1_vs_ediv.png')
# bottom/right cut profile (same lines as T3 H2): raster brightness across y=216/217 and x=423/424
def prof(im):
    L=im.max(-1).astype(int);return {'filas_212_220_col_350_410':[round(float(L[y,350:410].mean()),1) for y in range(212,221)],'cols_418_428_fil_130_200':[round(float(L[130:200,x].mean()),1) for x in range(418,429)]}
out['perfil_corte']={k:prof(v) for k,v in ras.items()}
(E/'comparar_captura.json').write_text(json.dumps(out,indent=1),encoding='utf-8')
print(json.dumps({k:v for k,v in out.items() if k!='grupo_resplandor'},indent=1));print(out['grupo_resplandor'])
