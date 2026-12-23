# DOBLE FILO H6 E-DIV build. Derived from A1+B1+C1 (outputs/doble_filo/c1/build/link_c1.cmd), nothing of C1 or its inputs is modified.
# Only the 26 generated EE units that call fpu_div() are recompiled, with EXACTLY the rescate/umac command (same tree, flags, vu.hpp overlay)
# plus two overlaid headers (src/fpu.hpp, src/generated.hpp). The other 28 units and every other object/library are the C1 ones.
# Controls: (1) reproducibility - one DIV unit recompiled with the ORIGINAL overlay must be byte-identical to its umac object;
#           (2) ODR guard - no linked object other than the 26 new ones may define fpu_div / div_rn.
import pathlib,subprocess,json,hashlib,re,shutil
E=pathlib.Path(__file__).resolve().parent;O=E.parents[1];R=O.parent
T=R/'work/tekken-phase62b-alpha';U=O/'claude/rescate/build/umac';C1B=O/'doble_filo/c1/build';ENV=O/'phase9/scripts/env.cmd'
B=E/'build';B.mkdir(exist_ok=True);assert not any(B.iterdir()),'build not empty';(B/'obj').mkdir();(B/'control').mkdir();X=B/'ediv';X.mkdir()
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
log=open(B/'construir.log','w',encoding='utf-8')
def run(cmd,cwd=B):
    log.write('> '+cmd+'\n');p=subprocess.run(cmd,shell=True,cwd=cwd,capture_output=True,text=True,errors='replace');log.write(p.stdout+p.stderr+'rc=%d\n'%p.returncode);log.flush();return p.returncode
info={'tree_head':subprocess.run(['git','-C',str(T),'rev-parse','HEAD'],capture_output=True,text=True).stdout.strip(),
      'tree_clean':subprocess.run(['git','-C',str(T),'status','--porcelain'],capture_output=True,text=True).stdout=='' }
assert info['tree_clean']
ex=(U/'compile_cmd_example.txt').read_text().strip()
units=sorted(p.name for p in (T/'generated/tekkentag').glob('unit_*.cpp') if 'fpu_div(' in p.read_text(encoding='utf-8',errors='replace'))
assert len(units)==26
inc=T/'runtime/include/ps2'
ov={'version':0,'case-sensitive':'false','roots':[
    {'type':'file','name':str(inc/'vu.hpp'),'external-contents':str(U/'hdr_vu.hpp')},
    {'type':'file','name':str(inc/'fpu.hpp'),'external-contents':str(E/'src/fpu.hpp')},
    {'type':'file','name':str(inc/'generated.hpp'),'external-contents':str(E/'src/generated.hpp')}]}
(B/'overlay_ediv.json').write_text(json.dumps(ov,indent=1),encoding='utf-8')
def cmd_for(unit,out,overlay):
    c=ex.replace(str(U/'overlay.json'),str(overlay)).replace(str(U/'obj'/'unit_0000.cpp.obj'),str(out)).replace(str(T/'generated'/'tekkentag'/'unit_0000.cpp'),str(T/'generated'/'tekkentag'/unit))
    assert str(out) in c and unit in c and str(overlay) in c,c
    return f'call "{ENV}" "{c.split(" -DPS2_GPU",1)[0]}" -DPS2_GPU'+c.split(' -DPS2_GPU',1)[1]
# (1) reproducibility control
ctl=B/'control'/(units[1]+'.obj');rc=run(cmd_for(units[1],ctl,U/'overlay.json'));assert rc==0
def sha_nots(p):
    b=bytearray(pathlib.Path(p).read_bytes());b[4:8]=bytes(4);return hashlib.sha256(bytes(b)).hexdigest()  # COFF header TimeDateStamp excluded
info['control']={'unidad':units[1],'umac_sha256':sha(U/'obj'/(units[1]+'.obj')),'recompilado_sha256':sha(ctl),'umac_sin_timestamp':sha_nots(U/'obj'/(units[1]+'.obj')),'recompilado_sin_timestamp':sha_nots(ctl)}
info['control']['identico']=info['control']['umac_sin_timestamp']==info['control']['recompilado_sin_timestamp']
assert info['control']['identico'],'recompilation not reproducible'
# E-DIV units
for u in units:
    assert run(cmd_for(u,B/'obj'/(u+'.obj'),B/'overlay_ediv.json'))==0,u
info['unidades_recompiladas']={u:{'umac':sha(U/'obj'/(u+'.obj')),'ediv':sha(B/'obj'/(u+'.obj'))} for u in units}
# objs.rsp: same order as umac, the 26 replaced
rsp=(U/'objs.rsp').read_text()
for u in units:
    assert rsp.count((U/'obj'/(u+'.obj')).as_posix())==1,u
    rsp=rsp.replace((U/'obj'/(u+'.obj')).as_posix(),(B/'obj'/(u+'.obj')).as_posix())
(B/'objs_ediv.rsp').write_text(rsp)
assert rsp.count((B/'obj').as_posix())==26
# link: C1 command with objs.rsp and output paths replaced
L=(C1B/'link_c1.cmd').read_text()
assert L.count(str(U/'objs.rsp'))==1;L=L.replace(str(U/'objs.rsp'),str(B/'objs_ediv.rsp'))
for nm in['ps2run.map','ps2run.exe','ps2run.lib','ps2run.pdb']:L=L.replace(str(C1B/'c1'/nm),str(X/nm))
assert str(C1B/'c1') not in L
(B/'link_ediv.cmd').write_text(L,encoding='ascii');assert run(f'"{B/"link_ediv.cmd"}"')==0
# (2) ODR guard: who defines fpu_div / div_rn among the link inputs
nm='"C:\\Program Files\\LLVM\\bin\\llvm-nm.exe"'
inputs=[x for x in re.findall(r'"([^"]+\.(?:obj|lib))"',L)]+[x for x in re.findall(r'"([^"]+\.obj)"',rsp)]
defs={}
for f in inputs:
    p=subprocess.run(f'{nm} --defined-only "{f}"',shell=True,capture_output=True,text=True,errors='replace').stdout
    hits=[l.split()[-1] for l in p.splitlines() if 'fpu_div' in l or 'div_rn' in l]
    if hits:defs[f]=sorted(set(hits))
info['odr_definiciones']={k.replace(str(O),'outputs'):v for k,v in defs.items()}
info['odr_ok']=all(str(B/'obj') in k for k in defs)
info['exe']={'ruta':str(X/'ps2run.exe'),'sha256':sha(X/'ps2run.exe'),'bytes':(X/'ps2run.exe').stat().st_size}
info['c1_exe_sha256']=sha(C1B/'c1/ps2run.exe')
for f in('src/fpu.hpp','src/generated.hpp'):info[f]=sha(E/f)
(E/'construir_ediv.json').write_text(json.dumps(info,indent=1),encoding='utf-8')
print(json.dumps({k:v for k,v in info.items() if k!='unidades_recompiladas'},indent=1))
