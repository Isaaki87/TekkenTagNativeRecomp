from pathlib import Path
import re,json,collections
r=Path.cwd();o=r/'outputs/phase17b';e=o/'evidence';lines=(r/'work/phase4-source/generated/vu0/vu0_exact.inc').read_text().splitlines();funcs={};cur=None
for n,l in enumerate(lines,1):
 m=re.match(r'static VU0_NATIVE_TARGET Vu0Metrics vu0_native_\w+_(\d+)\(',l)
 if m:cur=int(m[1]);funcs[cur]={'entry':cur,'start':n,'nodes':{}}
 m=re.match(r'L_(\d+):',l)
 if cur is not None and m:
  pc=int(m[1]);hi=int(re.search(r'upper_aot\(r,(\d+)u',l)[1]);lm=re.search(r'lower_aot\(u,(\d+)u',l);lo=int(lm[1])if lm else None
  funcs[cur]['nodes'][pc]={'pc':pc,'line':n,'hi':hi,'lo':lo,'major':lo>>25 if lo is not None else None,'stall':int(re.search(r'stalls\+=(\d+)u',l)[1]),'tail':[],'source':l}
 elif cur is not None and funcs[cur]['nodes'] and not l.startswith('static '):funcs[cur]['nodes'][pc]['tail'].append(l)
# Same microcode is duplicated per native entry; inspect each effective generated CFG separately.
readops={0x18:('MAC','FMEQ'),0x1a:('MAC','FMAND'),0x1b:('MAC','FMOR'),0x14:('STATUS','FSEQ'),0x16:('STATUS','FSAND'),0x17:('STATUS','FSOR'),0x10:('CLIP','FCEQ'),0x12:('CLIP','FCAND'),0x13:('CLIP','FCOR'),0x1c:('CLIP','FCGET')}
def pubs(n,channel):
 h=n['hi'];f=h&63;fd=h>>6&31;idx=fd*4+(f&3)
 if channel in ['MAC','STATUS']:
  flag=(f<0x3c and (f<=0xf or 0x18<=f<=0x1c or f in [0x1e,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2c,0x2d,0x2e]))or(f>=0x3c and (idx<=0xf or 0x18<=idx<=0x1c or idx in [0x1e,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2c,0x2d,0x2e]))
  # Returned target0 still publishes flags. Extended publishers targetACC.
  out=[{'pc':n['pc'],'kind':'upper','backdate':0}]if flag else []
  if n['major']==0x15:out.append({'pc':n['pc'],'kind':'FSSET','backdate':4})
  return out
 out=[]
 if n['major']==0x11:out.append({'pc':n['pc'],'kind':'FCSET','backdate':4})
 if f>=0x3c and idx==0x1f:out.append({'pc':n['pc'],'kind':'CLIP','backdate':0})
 return out
readers=[];graphs={}
for entry,F in funcs.items():
 nodes=F['nodes'];succ={};seen=set();q=collections.deque([(entry,False)])
 while q:
  key=q.popleft()
  if key in seen:continue
  seen.add(key);pc,stop=key;n=nodes[pc];out=[]
  if not stop:
   targets=list(dict.fromkeys(map(int,re.findall(r'goto L_(\d+);','\n'.join(n['tail'])))))
   for t in targets:
    assert t in nodes,(entry,pc,t)
    out.append((t,bool(n['hi']&0x40000000)))
  succ[key]=out;q.extend(out)
 pred=collections.defaultdict(list)
 for k,outs in succ.items():
  for dst in outs:pred[dst].append(k)
 F['reachable_states']=len(seen);F['reachable_pcs']=len({x[0]for x in seen});F['source_readers']=sum(n['major']in readops for n in nodes.values());F['max_stall']=max(n['stall']for n in nodes.values())
 graphs[str(entry)]={'entry':entry,'reachable_pcs':F['reachable_pcs'],'reachable_states':len(seen),'states':[{'pc':pc,'stop':stop,'successors':succ[(pc,stop)]}for pc,stop in sorted(seen)],'pubs':{str(pc):{'MAC':pubs(n,'MAC'),'CLIP':pubs(n,'CLIP')}for pc,n in nodes.items()}}
 for pc in sorted({x[0]for x in seen}):
  n=nodes[pc]
  if n['major']not in readops:continue
  channel,op=readops[n['major']];outcomes={};visited=set();pending=collections.deque();boundaries=[]
  for stop in [False,True]:
   key=(pc,stop)
   if key not in seen:continue
   if key==(entry,False):outcomes[(1,'INIT',0)]={'rank':1,'producer':'INIT','age':'>=17','path':[pc]}
   for prev in pred[key]:pending.append((prev,min(4,1+(n['stall']if channel=='CLIP'else 0)),0,[pc]))
  while pending:
   key,age,rank,path=pending.popleft();mark=(key,age,rank)
   if mark in visited:continue
   visited.add(mark);pn=nodes[key[0]];path=path+[key[0]];done=False
   for event in reversed(pubs(pn,channel)):
    rank+=1
    if age+event['backdate']>=4 or rank==8:
     k=(rank,event['pc'],event['backdate']);outcomes[k]={'rank':rank,'producer':event['pc'],'publication':event['kind'],'age':'>=4'if age>=4 else age+event['backdate'],'path_backwards':path,'fallback_at_8':rank==8 and age+event['backdate']<4};done=True;break
   if done:continue
   if key==(entry,False):outcomes[(rank+1,'INIT',0)]={'rank':rank+1,'producer':'INIT','age':'>=17','path_backwards':path}
   for prev in pred[key]:pending.append((prev,min(4,age+1+(pn['stall']if channel=='CLIP'else 0)),rank,path))
  ranks=sorted({x['rank']for x in outcomes.values()});typ='A'if len(ranks)==1 else 'D';row={'entry':entry,'pc':pc,'source_line':n['line'],'channel':channel,'op':op,'lower_word':hex(n['lo']),'destination_VI':1 if n['major']in [0x10,0x12,0x13]else(n['lo']>>16&15),'class':typ,'ranks':ranks,'expression':f"{'ch'if channel=='CLIP'else'mh'}-{ranks[0]} &7"if typ=='A'else None,'outcomes':list(outcomes.values()),'backward_states':len(visited),'reachable_stop_variants':[v for v in [False,True]if(pc,v)in seen]}
  assert ranks,(entry,pc)
  readers.append(row)
(e/'inventory.json').write_text(json.dumps(readers,indent=2));(e/'CFG-publications.json').write_text(json.dumps(graphs,indent=2));(e/'source-nodes.json').write_text(json.dumps({str(k):v['nodes']for k,v in funcs.items()},indent=2))
summary={'contract':'native full entry; FlagPipe starts16, timestamps0, mh/ch0; generated CFG both branch directions overapprox; E delay modeled; no arithmetic or VI feasibility pruning','source_unique_readers':len({x['pc']for x in readers}),'counts':{},'all_source_readers_per_copy':{str(k):v['source_readers']for k,v in funcs.items()},'max_stall_per_pair':max(f['max_stall']for f in funcs.values())}
for entry,F in funcs.items():
 rr=[x for x in readers if x['entry']==entry];summary['counts'][str(entry)]={'entry_hex':hex(entry),'reachable_PCs':F['reachable_pcs'],'readers':len(rr),'classes':dict(collections.Counter(x['class']for x in rr)),'channels':{c:dict(collections.Counter(x['class']for x in rr if x['channel']==c))for c in ['MAC','STATUS','CLIP']}}
(e/'summary.json').write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2))
